-- Feral Vitakinetic powers, Degenerating Touch, Feral Vita3 death revival, and Lab Shadow Urge crystals.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local function has_living_biology(target)
    if not target then
        return false
    end
    for _, sp_id in ipairs({ "ROBOT", "ROBOT_FLYING", "NETHER_EMANATION" }) do
        local gid = helpers.safe_id("species", sp_id)
        if gid then
            local r = services.creatures.has_species(target, gid)
            if r.ok and r.value == true then
                return false
            end
        end
    end
    return true
end

hooks.define({
    id = "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = (p and p.target) or helpers.resolve_actor(p)
        helpers.add_morale(victim, "morale_feeling_bad", -10, -60, 3600, 1800)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma_extreme",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = (p and p.target) or helpers.resolve_actor(p)
        helpers.add_morale(victim, "morale_feeling_bad", -15, -80, 10800, 5400)
        return true
    end,
})

local ENERVATING_TIERS = {
    { id = "mom:vitakinesis.feral_vitakin1_enervating_touch", eff = "effect_vitakinetic_health_down", kcal = 75, mon_int = nil },
    { id = "mom:vitakinesis.feral_vitakin2_enervating_touch", eff = "effect_vitakinetic_healing_down", kcal = 200, mon_int = 3 },
    { id = "mom:vitakinesis.feral_vitakin3_enervating_touch", eff = "effect_vitakinetic_healing_down_super", kcal = 350, mon_int = 3 },
}

for i = 1, #ENERVATING_TIERS do
    local t = ENERVATING_TIERS[i]
    hooks.define({
        id = t.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            local attacker = helpers.resolve_actor(p)
            local victim = helpers.resolve_target(p)
            local dur = helpers.rand_int(6200, 16200)
            if helpers.char_snap(victim) ~= nil then
                helpers.add_effect(victim, t.eff, dur)
                helpers.adjust_calories(victim, t.kcal, "-=", false)
                if helpers.char_snap(attacker) ~= nil then
                    helpers.adjust_calories(attacker, t.kcal, "+=", true)
                end
                return true
            end
            if victim then
                helpers.add_effect(victim, "effect_vitakinetic_health_down_monster", dur, nil, t.mon_int)
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:vitakinesis.vitakin_feral_vita3_degenerating_touch",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = helpers.resolve_target(p)
        if helpers.char_snap(victim) ~= nil then
            helpers.cast_spell(victim, "vita_feral_vitakin3_degenerating_touch", false, { hit_self = true })
            helpers.msg("Your flesh begins decaying before your eyes!", "bad", victim)
            return true
        end
        if victim and has_living_biology(victim) then
            helpers.creature_cast_spell(victim, "vita_feral_vitakin3_degenerating_touch_monster", { hit_self = true })
            helpers.msg("Your flesh begins decaying before your eyes!", "bad", victim)
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin3_death_effect_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_char_hp(actor, "ALL", 25, "=")
        helpers.add_effect(actor, "effect_feral_regeneration", helpers.rand_int(15, 30))
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin3_death_effect",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local dying = helpers.resolve_actor(p)
        local anchor = helpers.resolve_target(p) or dying
        local cs = helpers.creature_snap(anchor) or helpers.creature_snap(dying)
        local mg = helpers.safe_id("monster", "mon_feral_human_vita3_revived")
            or helpers.safe_id("monster_group", "mon_feral_human_vita3_revived")
        if cs and mg then
            services.spawns.population(mg, cs.position, { count = 1, min_radius = 0, max_radius = 0 })
        end
        hooks.call("mom:vitakinesis.vitakin3_death_effect_2", { actor = dying })
        return true
    end,
})

local function apply_degen_vars(victim, caster)
    local cs_c = caster and helpers.char_snap(caster) or nil
    local intel = (((cs_c and cs_c.stats and cs_c.stats.intelligence) or 0) + 10) / 20
    local lvl = caster and helpers.spell_level(caster, "vita_degenerating_touch") or 0
    local scale = caster and helpers.var_num(caster, "nether_attunement_power_scaling") or 1
    local min_dmg = ((lvl * 17) + 25) * intel * scale
    local max_dmg = ((lvl * 32) + 55) * intel * scale
    local min_dur = math.max(30 - ((lvl * intel) * scale), 15)
    local max_dur = math.max(75 - (((lvl * 2) * intel) * scale), 15)
    helpers.set_var(victim, "vitakinesis_intelligence", intel)
    helpers.set_var(victim, "vitakinesis_degen_power_level", lvl)
    helpers.set_var(victim, "nether_attunement_vitakinesis_scaling", scale)
    helpers.set_var(victim, "vitakinesis_degen_min_possible_damage", min_dmg)
    helpers.set_var(victim, "vitakinesis_degen_max_possible_damage", max_dmg)
    helpers.set_var(victim, "vitakinesis_degen_max_possible_monster_damage", helpers.rand_float(min_dmg, max_dmg))
    helpers.set_var(victim, "vitakinesis_degen_max_possible_limb_damage", helpers.rand_float(min_dmg, max_dmg))
    helpers.set_var(victim, "vitakinesis_degen_max_possible_limb_damage", (lvl * 25) + 30)
    helpers.set_var(victim, "vitakinesis_degen_min_possible_duration", min_dur)
    helpers.set_var(victim, "vitakinesis_degen_max_possible_duration", max_dur)
    helpers.set_var(victim, "vitakinesis_degen_duration", helpers.rand_float(min_dur, max_dur))
end

hooks.define({
    id = "mom:vitakinesis.vitakin_degenerating_touch_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = p and p.actor or nil
        local caster = p and p.target or nil
        if victim and has_living_biology(victim) then
            apply_degen_vars(victim, caster)
            helpers.set_var(victim, "vitakinesis_degen_max_possible_damage", ((caster and helpers.spell_level(caster, "vita_degenerating_touch") or 0) * 25) + 30)
            helpers.cast_spell(victim, "vita_degenerating_touch_self_monster", false, { hit_self = true })
            helpers.msg("Your target's flesh begins decaying before your eyes!", "bad", caster or victim)
            return true
        end
        helpers.msg("Your target has no biology to affect!", "bad", caster or victim)
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_degenerating_touch",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = p and p.actor or nil
        local caster = p and p.target or nil
        if helpers.char_snap(victim) ~= nil then
            apply_degen_vars(victim, caster)
            helpers.cast_spell(victim, "vita_degenerating_touch_self_character", false, { hit_self = true })
            helpers.msg("Your target's flesh begins decaying before your eyes!", "bad", caster or victim)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_degenerating_touch_2", { actor = victim, target = caster })
        return false
    end,
})

local SHADOW_URGE_CRYSTALS = { "biokinetic", "vitakinetic" }

for i = 1, #SHADOW_URGE_CRYSTALS do
    local kind = SHADOW_URGE_CRYSTALS[i]
    local sel_id = "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_" .. kind .. "_crystal"
    local sel_done_id = sel_id .. "_selected"
    local con_id = "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_" .. kind .. "_crystal_consume"
    local con_run_id = con_id .. "_run"

    hooks.define({
        id = sel_done_id,
        kind = "action",
        params = { actor = "creature?", target_item = "item?" },
        run = function(p)
            helpers.set_item_flag(helpers.resolve_item(p), "MOM_SHADOW_URGE_CHOICE", true)
            return true
        end,
    })

    hooks.define({
        id = sel_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.set_var(actor, "activated_shadow_urge_machine", "no")
            helpers.run_inv_items(actor, {
                mode = "manual",
                title = "Which crystal do you enter?",
                on_item = function(item)
                    hooks.call(sel_done_id, { actor = actor, target_item = item })
                end,
            })
            return true
        end,
    })

    hooks.define({
        id = con_run_id,
        kind = "action",
        params = { actor = "creature?", target_item = "item?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local item = helpers.resolve_item(p)
            if item then
                local snap = helpers.item_snap(item)
                if snap and snap.id then
                    helpers.consume_item(actor, snap.id, 1, 0)
                end
            end
            helpers.set_var(actor, "activated_shadow_urge_machine", "yes")
            return true
        end,
    })

    hooks.define({
        id = con_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.run_inv_items(actor, {
                mode = "random",
                filter = function(item)
                    return helpers.item_has_flag(item, "MOM_SHADOW_URGE_CHOICE")
                end,
                on_item = function(item)
                    hooks.call(con_run_id, { actor = actor, target_item = item })
                end,
            })
            return true
        end,
    })
end
