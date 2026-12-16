-- Electrokinesis personal battery, robot interface, power drain, and Nether failure checks.

local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_electrokin_personal_battery",
            spell = "electrokinetic_personal_battery",
            difficulty = 3,
            low_mult = 45, low_base = 600, high_mult = 90, high_base = 1800,
            max_delay = 14400,
            drain_hook = "mom:electrokinesis.electrokin_personal_battery_drain",
        })
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_personal_battery.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_effect(helpers.resolve_actor(p), "effect_electrokin_personal_battery")
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_personal_battery",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.end_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_electrokin_personal_battery",
            remove_before_maintenance = true,
        })
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_get_item_count_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "electrokin_personal_battery_item_count", helpers.var_num(actor, "electrokin_personal_battery_item_count") + 1)
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect_get_item_count",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_inv_items(actor, {
            mode = "all",
            criteria = { {} },
            on_item = function()
                hooks.call("mom:electrokinesis.electrokin_personal_battery_get_item_count_2", { actor = actor })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect_ammend_item_count",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local changed = false
        while true do
            local pwr = helpers.var_num(actor, "electrokin_personal_battery_power_count")
            local cnt = helpers.var_num(actor, "electrokin_personal_battery_item_count")
            if pwr >= 1 and cnt >= 1 and (pwr / cnt) < 1 then
                helpers.set_var(actor, "electrokin_personal_battery_item_count", cnt - 1)
                changed = true
            else
                break
            end
        end
        return changed
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect_power_items_distribution",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        local pwr = helpers.var_num(actor, "electrokin_personal_battery_power_count")
        if pwr >= 1 and item then
            local cap = helpers.bionic_power(item, "power_max") - helpers.bionic_power(item, "power")
            local max_indv = helpers.var_num(actor, "electrokin_personal_battery_max_indv_power")
            local used = math.min(cap, max_indv)
            helpers.set_var(actor, "electrokin_personal_battery_power_count_used", used)
            if used ~= 0 then
                helpers.set_bionic_power(item, used, "+=")
                helpers.set_var(actor, "electrokin_personal_battery_power_count", pwr - used)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect_power_items",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local before = helpers.var_num(actor, "electrokin_personal_battery_power_count")
        local cnt = helpers.var_num(actor, "electrokin_personal_battery_item_count")
        if before >= 1 and cnt >= 1 then
            helpers.run_inv_items(actor, {
                mode = "all",
                criteria = { {} },
                on_item = function(item)
                    hooks.call("mom:electrokinesis.electrokin_personal_battery_effect_power_items_distribution", {
                        actor = actor,
                        target_item = item,
                    })
                end,
            })
            local after = helpers.var_num(actor, "electrokin_personal_battery_power_count")
            if after >= 1 and after < before then
                hooks.call("mom:electrokinesis.electrokin_personal_battery_effect", { actor = actor })
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pwr = helpers.var_num(actor, "electrokin_personal_battery_power_count")
        if pwr >= 1 then
            helpers.set_var(actor, "electrokin_personal_battery_item_count", 0)
            hooks.call("mom:electrokinesis.electrokin_personal_battery_effect_get_item_count", { actor = actor })
            hooks.call("mom:electrokinesis.electrokin_personal_battery_effect_ammend_item_count", { actor = actor })
            local cnt = helpers.var_num(actor, "electrokin_personal_battery_item_count")
            helpers.set_var(actor, "electrokin_personal_battery_max_indv_power", cnt > 0 and math.floor(pwr / cnt) or 0)
            hooks.call("mom:electrokinesis.electrokin_personal_battery_effect_power_items", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_effect_begin",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokin_personal_battery") then
            local lvl = helpers.spell_level(actor, "electrokinetic_personal_battery")
            local mod = psionics.psionic_power_modifiers(actor)
            hooks.schedule(
                helpers.rand_int(math.max(60 - (lvl * 2.5 * mod), 5), math.max(240 - (lvl * 5 * mod), 10)),
                "mom:electrokinesis.electrokin_personal_battery_effect_begin",
                { actor = actor },
                actor and { scope = "character", actor = actor } or nil
            )
            helpers.set_var(actor, "electrokin_personal_battery_power_count", ((lvl / 5) + 1) * mod)
            hooks.call("mom:electrokinesis.electrokin_personal_battery_effect", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_initiate_real",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_electrokin_personal_battery") then
            return psionics.start_channeled_power(actor, {
                effect = "effect_electrokin_personal_battery",
                message = "The hair on your body stands up on end.",
                add_before_maintenance = true,
                spell = "electrokinetic_personal_battery",
                low_mult = 45, low_base = 600, high_mult = 90, high_base = 1800,
                max_delay = 14400,
                drain_hook = "mom:electrokinesis.electrokin_personal_battery_drain",
                on_start = function(a)
                    hooks.call("mom:electrokinesis.electrokin_personal_battery_effect_begin", { actor = a })
                end,
            })
        end
        hooks.call("mom:electrokinesis.electrokin_remove_personal_battery", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_personal_battery_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_nether_attunement_electrokinetic_power_drain") then
            hooks.call("mom:electrokinesis.electrokin_personal_battery_initiate_real", { actor = actor })
            return true
        end
        helpers.add_effect(actor, "effect_no_nether_attunement_from_channel", 0)
        helpers.msg("The power you channel vanishes into nothingness.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_use_robot_interface_activate",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        helpers.activate_item(item, actor, "ROBOTCONTROL")
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_use_robot_interface",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_inv_items(actor, {
            mode = "random",
            criteria = { { id = "electro_robot_interface" } },
            on_item = function(item)
                hooks.call("mom:electrokinesis.electrokin_use_robot_interface_activate", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_robot_interface",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.cast_spell(actor, "electro_spawn_robot_interface", false, nil)
        hooks.call("mom:electrokinesis.electrokin_use_robot_interface", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electronkinetic_monster_power_draining_electrokinetic_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_electrokin_personal_battery") then
            helpers.run_inv_items(actor, {
                mode = "random",
                criteria = { {} },
                on_item = function(item)
                    hooks.call("mom:psionic_learning.electronkinetic_monster_power_draining_inv_result", {
                        actor = actor,
                        target_item = item,
                    })
                end,
            })
            return true
        end
        helpers.set_char_val_extra(actor, "stamina", helpers.rand_int(0, 350) + 300, "-=")
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electro_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "ELECTROKINETIC") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_ELECTROKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "ELECTROKINETIC", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "electrokinetic_see_electric_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "electrokinetic_pain_immune_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "electrokinetic_hacking_interface_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electro_overload_zap",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokin_overload") then
            helpers.msg("Your muscles suddenly seize up!", "bad", actor)
            helpers.add_effect(actor, "downed", helpers.rand_int(2, 8))
            helpers.add_effect(actor, "stunned", helpers.rand_int(1, 4))
            hooks.schedule(helpers.rand_int(60, 2700), "mom:electrokinesis.electro_overload_zap", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.nether_effect_electrokinetic_power_drain_active",
    kind = "action",
    params = { target_item = "item?" },
    run = function(p)
        local item = helpers.resolve_item(p)
        helpers.set_bionic_power(item, helpers.rand_int(0, 2) + 1, "-=")
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.nether_effect_electrokinetic_power_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_nether_attunement_electrokinetic_power_drain") then
            hooks.schedule(
                helpers.rand_int(helpers.rand_float(30, 120), helpers.rand_float(90, 360)),
                "mom:electrokinesis.nether_effect_electrokinetic_power_drain",
                { actor = actor },
                actor and { scope = "character", actor = actor } or nil
            )
            helpers.run_inv_items(actor, {
                mode = "all",
                criteria = { {} },
                on_item = function(item)
                    hooks.call("mom:electrokinesis.nether_effect_electrokinetic_power_drain_active", { target_item = item })
                end,
            })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.nether_effect_check_electrokinetic_power_drain",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "ELECTROKINETIC" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 85,
            function(drain, diff)
                return helpers.clamp(drain - 120, 0, 70) + helpers.clamp((drain - 190) * 3.5, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 10
            end,
            function(drain)
                helpers.msg("Your skin breaks out in goosebumps.", "bad", actor)
                helpers.add_effect(actor, "effect_nether_attunement_electrokinetic_power_drain", 900 * helpers.rand_float(drain / 2, drain * 2))
                hooks.call("mom:electrokinesis.nether_effect_electrokinetic_power_drain", { actor = actor })
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:electrokinesis.powers_in_nether_check_electrokinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_ELECTROKINESIS")
    end,
})

hooks.define({
    id = "mom:electrokinesis.powers_in_nether_check_electrokinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "ELECTROKINETIC")
           and (p and p.school) == "ELECTROKINETIC"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:electrokinesis.powers_in_nether_check_electrokinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.psionics_electrokinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "ELECTROKINETIC")
           and (p and p.school) == "ELECTROKINETIC"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_electrokinesis"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_electrokin_overload", (5 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            hooks.call("mom:electrokinesis.electro_overload_zap", { actor = actor })
            return true
        end
        return false
    end,
})
