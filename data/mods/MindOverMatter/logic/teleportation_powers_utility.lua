-- Teleportation utility powers: item apport, matrix boost, carried volume, vortex, summons, and blink/farstep/loci/phase.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local function is_dimensionally_anchored(actor)
    return helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR")
        or helpers.has_flag(actor, "DIMENSIONAL_ANCHOR")
        or helpers.has_flag(actor, "TELEPORT_LOCK")
end

hooks.define({
    id = "mom:teleportation_powers.teleport_item_apport_fail",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("You must be holding something to apport it.", "neutral", helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_item_apport_item_does_not_qualify",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("The air around the item wavers, but nothing happens.  The item is too large.", "neutral", helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_item_apport_item_qualifies",
    kind = "action",
    params = { actor = "creature?", target_item = "item?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        local pos = nil
        if helpers.is_avatar(actor) then
            local range = math.max(1, math.min(60, math.floor((helpers.spell_level(actor, "teleport_item_apport") * 2) + 4)))
            pos = services.targeting.choose_visible_map_square(services.translate("Select apport location."), range)
        else
            pos = (p and p.pos) or helpers.get_tripoint(actor, "teleporter_item_apport_location")
        end
        if pos then
            helpers.set_var(actor, "teleporter_item_apport_location", pos)
            if helpers.terrain_has_flag(pos, "WALL") or helpers.terrain_has_flag(pos, "DOOR") then
                helpers.msg("You cannot apport an item inside a solid object.", "bad", actor)
            else
                if item then
                    helpers.teleport(item, pos)
                end
                helpers.msg("The item in your hands grows freezing cold for a moment before vanishing.", "neutral", actor)
            end
        else
            helpers.msg("Canceled", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_item_apport_next",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local limit = ((helpers.spell_level(actor, "teleport_item_apport") * 2500) + 2000) * psionics.psionic_power_modifiers(actor)
        helpers.run_inv_items(actor, {
            slot = "wielded",
            mode = "all",
            filter = function(item)
                local vol = helpers.creature_volume(item)
                return vol > 0 and vol <= limit
            end,
            on_item = function(item)
                hooks.call("mom:teleportation_powers.teleport_item_apport_item_qualifies", {
                    actor = actor,
                    target_item = item,
                    pos = p and p.pos or nil,
                })
            end,
            on_empty = function(a)
                hooks.call("mom:teleportation_powers.teleport_item_apport_item_does_not_qualify", { actor = a })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_item_apport",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_inv_items(actor, {
            slot = "wielded",
            mode = "all",
            filter = function(item) return helpers.creature_volume(item) > 0 end,
            on_item = function()
                hooks.call("mom:teleportation_powers.teleport_item_apport_next", p)
            end,
            on_empty = function(a)
                hooks.call("mom:teleportation_powers.teleport_item_apport_fail", { actor = a })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEPORTER") and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_TELEPORTATION") then
            helpers.set_spell_adj(actor, "caster_level", "TELEPORTER", "", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_wielded",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        helpers.set_var(actor, "teleport_total_carried_volume", helpers.var_num(actor, "teleport_total_carried_volume") + helpers.creature_volume(item))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_worn",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        helpers.set_var(actor, "teleport_total_carried_volume", helpers.var_num(actor, "teleport_total_carried_volume") + helpers.creature_volume(item))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_self_carried_volume_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "teleport_total_carried_volume", 0)
        helpers.run_inv_items(actor, {
            slot = "worn",
            mode = "all",
            filter = function(item) return helpers.creature_volume(item) > 0 end,
            on_item = function(item)
                hooks.call("mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_worn", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        helpers.run_inv_items(actor, {
            slot = "wielded",
            mode = "all",
            filter = function(item) return helpers.creature_volume(item) > 0 end,
            on_item = function(item)
                hooks.call("mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_wielded", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        helpers.msg("Your carried volume is <u_val:teleport_total_carried_volume>.", "debug", actor)
        return true
    end,
})

local VORTEX_SPELLS = {
    [0] = "teleport_collapse_01",
    [4] = "teleport_collapse_02",
    [8] = "teleport_collapse_03",
    [12] = "teleport_collapse_04",
    [16] = "teleport_collapse_05",
    [20] = "teleport_collapse_06",
    [24] = "teleport_collapse_07",
}

hooks.define({
    id = "mom:teleportation_powers.teleport_spacial_vortex",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.cast_spell(actor, "psionic_drained_difficulty_four", false, { hit_self = true })
        local spell_id = VORTEX_SPELLS[helpers.spell_level(actor, "teleport_collapse")]
        if spell_id then
            helpers.cast_spell(actor, spell_id, false, { targeted = true })
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_summon",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local cs = helpers.creature_snap(helpers.resolve_actor(p))
        local mg = helpers.safe_id("monster_group", "GROUP_NETHER_BREACH")
        if cs and mg then
            services.spawns.population(mg, cs.position, { count = helpers.rand_int(1, 3), min_radius = 2, max_radius = 6 })
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_summon_lab_devourer",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local cs = helpers.creature_snap(helpers.resolve_actor(p))
        local mg = helpers.safe_id("monster_group", "GROUP_NETHER_LAB_DEVOURER_BREACH")
        if cs and mg then
            services.spawns.population(mg, cs.position, { count = helpers.rand_int(1, 3), min_radius = 1, max_radius = 3 })
        end
        return true
    end,
})

local function try_volume_teleport(actor, spell_id, mult, base, dbg_fmt, dbg_vars, on_ok, fail_msg)
    if is_dimensionally_anchored(actor) then
        helpers.msg("You feel a strange, inward force.", "bad", actor)
        return false
    end
    hooks.call("mom:teleportation_powers.teleport_self_carried_volume_checker", { actor = actor })
    local lim = ((helpers.spell_level(actor, spell_id) * mult) + base) * psionics.psionic_power_modifiers(actor)
    local vars = {}
    for _, key in ipairs(dbg_vars) do
        vars[key] = lim
    end
    helpers.msg(dbg_fmt, "debug", actor, nil, vars)
    if helpers.var_num(actor, "teleport_total_carried_volume") <= lim then
        on_ok(actor)
    elseif fail_msg then
        helpers.msg(fail_msg, "bad", actor)
    else
        hooks.call("mom:teleportation_gateways.teleporter_gateway_message_carrying_too_much", { actor = actor })
    end
    return true
end

hooks.define({
    id = "mom:teleportation_powers.teleport_blink_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return try_volume_teleport(
            actor,
            "teleport_blink",
            3500,
            5000,
            "Your Blink volume limit is <context_val:teleport_blink_limit>.",
            { "teleport_blink_limit" },
            function(a)
                helpers.cast_spell(a, "teleport_blink_real", false, {
                    hit_self = true,
                    min_level = math.floor(helpers.spell_level(a, "teleport_blink")),
                })
                helpers.msg("You vanish and reappear nearby.", "neutral", a)
            end,
            "You attempt to teleport to somewhere nearby, but your skin merely tingles and nothing happens.  You're carrying too much."
        )
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_farstep_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return try_volume_teleport(
            actor,
            "teleport_farstep",
            5000,
            8000,
            "Your Farstep volume limit is <context_val:teleport_farstep_limit>.",
            { "teleport_farstep_limit" },
            function(a)
                helpers.cast_spell(a, "teleport_farstep_real", false, { targeted = true })
                helpers.msg("There is a moment of darkness and terrible cold, and you are somewhere else.", "neutral", a)
            end,
            nil
        )
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_loci_technique",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_teleport_loci_establishment") then
            helpers.msg("You are currently not concentrating on [Ψ]Loci Establishment!", "neutral", actor)
            return false
        end
        return try_volume_teleport(
            actor,
            "teleport_loci_technique",
            5000,
            8000,
            "Your Loci Technique volume limit is <context_val:teleport_loci_technique_limit>.",
            { "teleport_loci_technique_limit" },
            function(a)
                helpers.teleport(a, helpers.get_tripoint(a, "teleporter_loci_establishment_loc"))
            end,
            nil
        )
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_phase_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return try_volume_teleport(
            actor,
            "teleport_phase",
            5000,
            10000,
            "Your Phase volume limit is <context_val:teleport_blink_limit>.",
            { "teleport_phase_limit", "teleport_blink_limit" },
            function(a)
                helpers.cast_spell(a, "teleport_phase_real", false, {
                    targeted = true,
                    min_level = math.floor(helpers.spell_level(a, "teleport_phase")),
                })
                helpers.msg("There is a brief moment of darkness and terrible cold, and you are somewhere else.", "neutral", a)
            end,
            "You attempt to phase through the barrier, but your skin merely tingles and nothing happens.  You're carrying too much."
        )
    end,
})
