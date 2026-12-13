-- Teleportation psionic powers, maintained channels, blink/farstep/phase/apport, and Nether checks.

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

local function on_sky_island_z(actor)
    local z = helpers.creature_z(actor)
    if (helpers.at_om_location(actor, "open_air") or helpers.near_om_loc(actor, "sky_island_subcore", 1)) and z == 6 then
        return true
    end
    if helpers.near_om_loc(actor, "sky_island_core", 1) and z == 7 then
        return true
    end
    if helpers.at_om_location(actor, "open_air") and (z == 8 or z == 9) then
        return true
    end
    return false
end

local STANDARD_CHANNELED = {
    {
        effect = "effect_teleport_ephemeral_walk",
        spell = "teleport_ephemeral_walk",
        difficulty = 6,
        low_mult = 10, low_base = 30, high_mult = 30, high_base = 300,
        drain_hook = "mom:teleportation_powers.teleport_ephemeral_walk_drain",
        remove_hook = "mom:teleportation_powers.teleport_remove_ephemeral_walk",
        init_hook = "mom:teleportation_powers.teleport_ephemeral_walk_initiate",
        start_msg = "You feel a strange coolness as matter around you feels somehow less solid.",
    },
    {
        effect = "effect_teleport_reactive_displacement",
        spell = "teleport_reactive_displacement",
        difficulty = 5,
        low_mult = 2, low_base = 20, high_mult = 4, high_base = 200,
        start_low_mult = 1,
        drain_hook = "mom:teleportation_powers.teleport_reactive_displacement_drain",
        remove_hook = "mom:teleportation_powers.teleport_remove_reactive_displacement",
        init_hook = "mom:teleportation_powers.teleport_reactive_displacement_initiate",
        start_msg = "You are prepared to displace your attackers.",
    },
    {
        effect = "effect_teleport_stride",
        spell = "teleport_stride",
        difficulty = 3,
        low_mult = 3, low_base = 30, high_mult = 4, high_base = 300,
        drain_hook = "mom:teleportation_powers.teleport_stride_drain",
        remove_hook = "mom:teleportation_powers.teleport_remove_stride",
        init_hook = "mom:teleportation_powers.teleport_stride_initiate",
        start_msg = "Your steps are taking you further than your eyes tell you they should.",
    },
    {
        effect = "effect_teleport_warped_strikes",
        spell = "teleport_warped_strikes",
        low_mult = 10, low_base = 30, high_mult = 30, high_base = 300,
        drain_hook = "mom:teleportation_powers.teleport_warped_strikes_drain",
        remove_hook = "mom:teleportation_powers.teleport_remove_warped_strikes",
        init_hook = "mom:teleportation_powers.teleport_warped_strikes_initiate",
        start_msg = "You are ready to momentarily warp space to coincide with your attacks.",
    },
    {
        effect = "effect_teleport_warper_combat",
        spell = "teleport_warper_combat",
        difficulty = 9,
        low_mult = 3.5, low_base = 23, high_mult = 8.5, high_base = 97,
        drain_hook = "mom:teleportation_powers.teleport_warper_combat_drain",
        remove_hook = "mom:teleportation_powers.teleport_remove_warper_combat",
        init_hook = "mom:teleportation_powers.teleport_warper_combat_initiate",
        start_msg = "The world jerks as you start continually blinking from place to place.",
        maintenance = 2,
    },
}

for i = 1, #STANDARD_CHANNELED do
    local spec = STANDARD_CHANNELED[i]
    hooks.define({
        id = spec.drain_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.maintain_channeled_power(helpers.resolve_actor(p), spec)
        end,
    })

    hooks.define({
        id = spec.remove_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.has_effect(helpers.resolve_actor(p), spec.effect)
        end,
    })

    hooks.define({
        id = spec.remove_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.end_channeled_power(helpers.resolve_actor(p), {
                effect = spec.effect,
                maintenance = spec.maintenance,
            })
        end,
    })

    hooks.define({
        id = spec.init_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, spec.effect) then
                return psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    maintenance = spec.maintenance,
                    spell = spec.spell,
                    low_mult = spec.start_low_mult or spec.low_mult,
                    low_base = spec.low_base,
                    high_mult = spec.high_mult,
                    high_base = spec.high_base,
                    drain_hook = spec.drain_hook,
                })
            end
            hooks.call(spec.remove_hook, { actor = actor })
            return false
        end,
    })
end

hooks.define({
    id = "mom:teleportation_powers.teleport_loci_establishment_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_teleport_loci_establishment",
            spell = "teleport_loci_establishment",
            difficulty = 6,
            low_mult = 2, low_base = 20, high_mult = 4, high_base = 200,
            drain_hook = "mom:teleportation_powers.teleport_loci_establishment_drain",
        })
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_remove_loci_establishment.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_effect(helpers.resolve_actor(p), "effect_teleport_loci_establishment")
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_remove_loci_establishment",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.end_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_teleport_loci_establishment",
        })
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_loci_establishment_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_teleport_loci_establishment") then
            local loc = helpers.find_location(actor, { wopts = { min_radius = 0, max_radius = 0 } })
            if loc then
                helpers.set_var(actor, "teleporter_loci_establishment_loc", loc)
            end
            return psionics.start_channeled_power(actor, {
                effect = "effect_teleport_loci_establishment",
                message = "You've established a locus to return to later.",
                add_before_maintenance = true,
                spell = "teleport_loci_establishment",
                low_mult = 1, low_base = 20, high_mult = 4, high_base = 200,
                drain_hook = "mom:teleportation_powers.teleport_loci_establishment_drain",
            })
        end
        hooks.call("mom:teleportation_powers.teleport_remove_loci_establishment", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.eco_teleporter_cancelling_attuning_cancels_attune",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.activity) == "ACT_PSI_TELEPORTER_ATTUNING"
           and helpers.has_effect(actor, "effect_teleporter_attuning_to_area") then
            helpers.remove_effect(actor, "effect_teleporter_attuning_to_area")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.drain_effect_check_teleport_lock",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "TELEPORTER" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 85,
            function(drain, diff)
                return helpers.clamp((drain - 120) * 1.5, 0, 105) + helpers.clamp((drain - 190) * 3.5, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 20
            end,
            function(drain)
                helpers.msg("Your skin feels tight!", "bad", actor)
                helpers.add_effect(actor, "effect_psi_teleport_lock", 30 * helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:teleportation_powers.feral_teleporter_teleportion_touch",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p)
        if not helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR") and not helpers.has_flag(actor, "TELESTOP") then
            helpers.creature_cast_spell(caster, "teleport_blink_monster", { min_level = 5 })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.si_pre_teleport_location_checking",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local loc = helpers.creature_pos(actor)
        if on_sky_island_z(actor) then
            if loc then
                helpers.set_var(actor, "mom_si_on_sky_island_location", loc)
            end
            helpers.set_var(actor, "started_teleport_on_island", 1)
        else
            if loc then
                helpers.set_var(actor, "mom_si_on_ground_location", loc)
            end
            helpers.set_var(actor, "started_teleport_on_island", 0)
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.si_pre_teleport_post_teleport_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.teleport(actor, helpers.get_global_tripoint("OM_HQ_origin"), { force = true })
        helpers.notice("With an internal twist, you're suddenly back on the island.", actor)
        helpers.remove_effect(actor, "warpsickness")
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.si_post_teleport_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local started = helpers.var_num(actor, "started_teleport_on_island")
        local on_island = on_sky_island_z(actor)
        if started == 0 and on_island then
            if helpers.has_trait(actor, "awayfromhome") then
                helpers.teleport(actor, helpers.get_tripoint(actor, "mom_si_on_ground_location"), { force = true })
                helpers.notice("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules.", actor)
                helpers.set_global("timeawayfromhome", helpers.global_num("timeawayfromhome") + 1)
            end
            return true
        end
        if started == 1 and not on_island then
            helpers.notice("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules.", actor)
            helpers.add_effect(actor, "warpsickness", -1, nil, 3)
            local bonus = helpers.global_num("bonuspulses")
            local turns = math.floor(180 * (bonus > 0 and (bonus * 60) or 1))
            hooks.schedule(turns, "mom:teleportation_powers.si_pre_teleport_post_teleport_followup", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        end
        return false
    end,
})

local PRE_TP_SPELLS = {
    teleport_farstep = true,
    teleport_loci_technique = true,
    teleport_gateway = true,
    teleport_dilated_gateway = true,
}

hooks.define({
    id = "mom:teleportation_powers.si_pre_teleport_power_checking",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if PRE_TP_SPELLS[(p and p.spell) or ""] then
            hooks.schedule(1, "mom:teleportation_powers.si_post_teleport_followup", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.nether_effect_check_teleportation_incorporeality",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.spell) == "teleport_ephemeral_walk" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 85,
            function(drain, diff)
                return helpers.clamp((drain - 125) * 1.5, 0, 75)
                    + helpers.clamp((drain - 175) * 3, 0, 180)
                    + helpers.clamp((drain - 235) * 5, 0, 300)
                    + psionics.nether_attune_difficulty_scaler(diff)
                    + 40
            end,
            function(drain)
                helpers.msg("Your body has as much substance as smoke!", "bad", actor)
                helpers.add_effect(actor, "incorporeal", helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:teleportation_powers.powers_in_nether_check_teleportation_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_TELEPORTATION")
    end,
})

hooks.define({
    id = "mom:teleportation_powers.powers_in_nether_check_teleportation",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEPORTER")
           and (p and p.school) == "TELEPORTER"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:teleportation_powers.powers_in_nether_check_teleportation_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.psionics_teleporter_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "TELEPORTER")
           and (p and p.school) == "TELEPORTER"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_teleportation"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_portal_storm_teleport", (1 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleporter_attuned_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You have successfully memorized the local area, and may now return to it with your powers.", "good", actor)
        if actor then
            services.activities.cancel(actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleporter_attuning_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("You concentrate and begin memorizing every detail of the current area you are in.", "neutral", helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleporter_triffid_summon_allies",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cs = helpers.creature_snap(actor)
        local mg = helpers.safe_id("monster_group", "GROUP_TRIFFID_HEARTGUARDS")
        if cs and mg then
            services.spawns.population(mg, cs.position, { count = helpers.rand_int(1, 2), min_radius = 2, max_radius = 6 })
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_displacement_check",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        local reactive = helpers.has_effect(caster, "effect_teleport_reactive_displacement")
        if not helpers.has_flag(actor, "TELEPORT_IMMUNE")
           and not helpers.has_flag(actor, "TELESTOP")
           and not helpers.has_flag(actor, "DIMENSIONAL_ANCHOR")
           and not helpers.has_flag(actor, "TELEPORT_LOCK") then
            local cs = helpers.char_snap(caster)
            local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
            local lvl = helpers.spell_level(caster, "teleport_displacement")
            local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
            helpers.set_var(actor, "teleportation_intelligence", intel)
            helpers.set_var(actor, "teleportation_intelligence_power_level", lvl)
            helpers.set_var(actor, "nether_attunement_teleportation_scaling", scale)
            local vol = helpers.creature_volume(actor)
            if vol > 0 and vol <= (((lvl * 12500) + 25000) * intel * scale) then
                helpers.cast_spell(actor, "teleport_blink_real", false, { hit_self = true, min_level = 10 })
                helpers.msg(
                    reactive and "As <u_name> strikes you, they are suddenly somewhere else" or "You touch <u_name> and they are suddenly somewhere else",
                    "good",
                    caster,
                    nil,
                    nil
                )
            elseif not reactive then
                helpers.msg("You touch <u_name> but nothing happens.  They are too big to teleport.", "bad", caster)
            end
            return true
        end
        if not reactive then
            helpers.msg("You touch <u_name> but nothing happens at all.", "bad", caster)
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_ephemeral_walk_additional_stamina_cost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_teleport_ephemeral_walk") then
            helpers.set_char_val_extra(actor, "stamina", math.max(150 - (helpers.spell_level(actor, "teleport_ephemeral_walk") * 4), 50), "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_powers.teleport_external_teleport",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local traveler = helpers.resolve_target(p)
        helpers.teleport(traveler, helpers.get_tripoint(actor, "dilated_gateway_location"), { force_safe = true })
        helpers.msg("<u_name> vanishes!", "neutral", actor, traveler)
        return true
    end,
})
