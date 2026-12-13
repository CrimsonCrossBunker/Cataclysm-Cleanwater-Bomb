local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local wg = require("logic.shared.weather_glamour")

local function is_outside(actor)
    local snap = core.char_snap(actor)
    return snap ~= nil and snap.creature ~= nil and snap.creature.outside == true
end

hooks.define({
    id = "xedra:lilin_werewolf.check_to_summon_revenant_moon_dark_outside",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.moon_phase() == 4 and is_outside(actor) and services.gameplay.environment.is_night() then
            core.msg("You utter the last words of the ritual and the revenant suddently animates, disappears and reappears nearby, a deadly glare in its eyes.", "mixed", actor)
            local cs = core.creature_snap(actor)
            local mg = core.safe_id("monster", "mon_luna_attuned_revenant") or core.safe_id("monster_group", "mon_luna_attuned_revenant")
            if cs and mg then
                local sr = services.spawns.population(mg, cs.position, {
                    count = 1,
                    min_radius = 20,
                    max_radius = 25,
                })
                if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                    core.msg("You see a flash of moonlight surrounding a tall, slender being.", "warning", actor)
                end
            end
            core.remove_item(actor, "revenant_effigy")
            core.assign_mission(actor, "MISSION_KILL_LUNA_ATTUNED")
            core.schedule(86400, "xedra:lilin_werewolf.remove_luna_mission", { actor = actor })
            return true
        end
        core.msg("The revenant cannot be animated unless a sufficient amount of the light of a full moon shines upon it.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.check_to_summon_revenant",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("xedra:lilin_werewolf.check_to_summon_revenant_moon_dark_outside", { actor = core.resolve_actor(p) })
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.remove_luna_mission",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.abandon_mission(core.resolve_actor(p), "MISSION_KILL_LUNA_ATTUNED")
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.scenario_revenant_periodic_fix_needs",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_profession(actor, "xedra_revenant_prof") then
            return core.deact_char(actor, "eoc_deact:EOC_SCENARIO_REVENANT_PERIODIC_FIX_NEEDS")
        end
        local snap = core.char_snap(actor)
        local needs = snap and snap.needs or {}
        if (needs.stored_kcal or 0) < 118000 then
            core.adjust_calories(actor, 118000, "=", core.global_num("true") ~= 0)
        end
        if (needs.sleepiness or 0) > 0 then
            core.set_char_val_extra(actor, "sleepiness", 0, "=")
        end
        if core.char_val_extra(actor, "sleep_deprivation") > 0 then
            core.set_char_val_extra(actor, "sleep_deprivation", 0, "=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.shabriri_reduce_anger",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.set_char_val_extra(actor, "anger", 50, "-=")
        core.set_char_val_extra(actor, "morale", 30, "-=")
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.war_form_shift_back_on_sleep",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "WEREWOLF_HYBRID_FORM_TRAITS") then
            core.deactivate_trait(actor, "WEREWOLF_HYBRID_FORM")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.werewolf_summon_fog_remove",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if core.global_num("magic_weather_dense_fog") == 1 then
            local actor = core.resolve_actor(p)
            if is_outside(actor) then
                core.msg("The thick fog begins to disperse.", "neutral", actor)
            end
            wg.clear_dense_fog_weather(actor, nil, false)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.werewolf_summon_fog",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("magic_weather_dense_fog") ~= 1 then
            if is_outside(actor) then
                core.msg("A thick fog begins to rise.", "neutral", actor)
            end
            core.set_global("magic_weather_dense_fog", 1)
            core.add_effect(actor, "effect_controlling_weather_fog", 21600)
            core.schedule(core.rand_int(15, 45), "xedra:paraclesians.call_next_weather")
            local t1 = formulas.werewolf_tier_one_traits(actor)
            local t2 = formulas.werewolf_tier_two_traits(actor)
            local t3 = formulas.werewolf_tier_three_traits(actor)
            local t4 = formulas.werewolf_tier_four_traits(actor)
            local t5 = formulas.werewolf_tier_five_traits(actor)
            local lo = math.min(186.52 + (t1 * 9.5) + (t2 * 18.12) + (t3 * 27.5) + (t4 * 41.85) + (t5 * 68.52), 3600)
            local hi = math.min(318.5 + (t1 * 21.5) + (t2 * 39.5) + (t3 * 55.1) + (t4 * 95.21) + (t5 * 157.05), 9000)
            core.schedule(core.rand_int(lo, hi), "xedra:lilin_werewolf.werewolf_summon_fog_remove", { actor = actor })
            return true
        end
        wg.clear_dense_fog_weather(actor, "You release your command over the fog and it begins to disperse.", true)
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.werewolf_triggers_red_handed_rage_chance",
    kind = "action",
    params = { actor = "creature?", target = "creature?", damage = "number?" },
    run = function(p)
        if services.random.native_int(0, 15) > 14 then
            core.add_effect(core.resolve_actor(p), "effect_werewolf_red_handed_rage_monster", 10)
            return true
        end
        return false
    end,
})
