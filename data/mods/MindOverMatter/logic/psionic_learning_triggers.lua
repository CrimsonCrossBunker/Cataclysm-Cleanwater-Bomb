-- Psionic world/character trigger hooks, Xedra interaction hooks, AEA hazards, and nether location boosts.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

hooks.define({
    id = "mom:psionic_learning.dimensional_anchor_will_cancel_powers",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_psi_dimensionally_anchored" then
            helpers.add_effect(actor, "effect_mom_dimensionally_anchored_eventually_cancel_concentration", 100)
            hooks.call("mom:psionic_learning.mom_dimensional_anchor_will_cancel_powers_escalating_checker", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.fifth_sun_on_seeing_yrax_apeirohedron",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "FIFTH_SUN_PEOPLE")
           and helpers.var_str(actor, "fifth_sun_and_seen_yrax_apeirohedron", "") ~= "yes" then
            helpers.set_var(actor, "fifth_sun_and_seen_yrax_apeirohedron", "yes")
            helpers.msg(
                "A shiver runs down your spine as the golden shape suddenly looms out of the impenetrable abyss.  This is beyond anything possible on this primitive world.  It is beyond even anything in the huecachane civilizations known to the Ēxcan Tlahtōlōyan.  This is a thing of the First Sun, and before it you are as an ant at the feet of the gods.",
                "mixed",
                actor
            )
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.hound_speed_adjustment",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if not helpers.has_effect(actor, "effect_hound_extended_speed_bonus") then
            helpers.add_effect(actor, "effect_hound_extended_speed_bonus", 300)
            helpers.add_effect(target, "effect_mom_tindalos_hounds_corrupted_stride", 300)
            return true
        end
        helpers.remove_effect(actor, "effect_hound_extended_speed_bonus")
        helpers.remove_effect(target, "effect_mom_tindalos_hounds_corrupted_stride")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.premonition_quiet_farmstead_warning",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_clair_premonition")
           and not helpers.has_effect(actor, "effect_premonition_quiet_farm_limiter")
           and not helpers.has_trait(actor, "NOT_GLASS")
           and (helpers.near_om_loc(actor, "unvitrified_farm_1", 2) or helpers.near_om_loc(actor, "unvitrified_farm_0", 2)) then
            helpers.notice("As you approach the farmhouse the hair rises on the back of your neck.  Despite the calm appearance you have a distinct sense of danger here.  Things are not as they seem.", actor)
            helpers.add_effect(actor, "effect_premonition_quiet_farm_limiter", 86400)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.xe_noetic_range_booster_active_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_ench_bio_psi_range_increaser") then
            helpers.set_spell_adj(actor, "range", "", "", "", 1, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.xe_noetic_range_booster_active_headaches_and_fever",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_bionic(actor, "bio_psi_range_increaser") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_HEADACHES_AND_FEVER", 1)
            end
            return false
        end
        if helpers.has_effect(actor, "effect_ench_bio_psi_range_increaser") then
            helpers.msg("Your head begins to pound.", "bad", actor)
            helpers.add_effect(actor, "psionic_overload", helpers.rand_float(900, 1800))
            if helpers.rand_int(0, 10) > 5 then
                helpers.add_effect(actor, "effect_pyrokin_overload", helpers.rand_float(1800, 10800))
                helpers.msg("You feel feverish.", "bad", actor)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.xe_noetic_range_booster_possession_headaches_and_fever",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_bionic(actor, "bio_psi_range_increaser") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_MOM_XE_NOETIC_RANGE_BOOSTER_POSSESSION_HEADACHES_AND_FEVER", 1)
            end
            return false
        end
        if helpers.rand_int(0, 1) == 1 then
            helpers.msg("Your head begins to pound.", "bad", actor)
            helpers.add_effect(actor, "psionic_overload", helpers.rand_float(900, 1800))
        end
        if helpers.rand_int(0, 10) > 8 then
            helpers.add_effect(actor, "effect_pyrokin_overload", helpers.rand_float(1800, 10800))
            helpers.msg("You feel feverish.", "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.xe_torpor_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_vampire_torpor" then
            hooks.call("mom:psionic_maintenance.end_psi_powers_maintained", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.aea_fear_aura",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor ~= nil then
            if not helpers.has_flag(actor, "TEEP_IMMUNE") and not helpers.has_flag(actor, "TEEPSHIELD") then
                helpers.add_effect(actor, "psi_stunned", 1 + helpers.rand_int(0, 4))
                helpers.set_char_val_extra(actor, "morale", 20 + helpers.rand_int(0, 40), "-=")
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.aea_intensify_nearby_flames_action",
    kind = "action",
    params = { pos = "tripoint?" },
    run = function(p)
        local pos = p and p.pos or nil
        if pos then
            helpers.add_field_area(pos, "fd_fire", { radius = 0, intensity = 1 })
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.aea_intensify_nearby_flames",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local origin = helpers.creature_pos(actor)
        if origin then
            local pg = services.world.points_nearby(origin, { max_radius = math.floor(5 + helpers.rand_int(0, 10)) })
            for _, pt in ipairs((pg and pg.items) or {}) do
                if helpers.pos_in_field(pt.position, "fd_fire") then
                    hooks.call("mom:psionic_learning.aea_intensify_nearby_flames_action", { pos = pt.position })
                end
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.observed_effect_hearing_sounds",
    kind = "action",
    params = {},
    run = function(_)
        services.messages.add(services.snippets.native_random("observed_effect_hearing_sounds") or "", "neutral")
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.perk_in_the_zone_actual_cost_adjustment",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_perk_in_the_zone") then
            helpers.set_spell_adj(actor, "cost", "", "", "", -0.25, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.perk_mind_cry_take_damage",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cs = helpers.creature_snap(actor)
        local pain = (cs and cs.perceived_pain) or 0
        if helpers.has_trait(actor, "perk_mind_cry") and pain >= 10 and helpers.prob(1, 100) then
            helpers.cast_spell(actor, "telepathic_blast_radius_mind_cry", false, nil)
            helpers.msg("You involuntarily let out a psychic shriek.", "mixed", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.powers_in_nether_location_checker_in_nether_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.var_num(actor, "using_appropriate_matrix_crystal_for_dissipation") ~= 1 then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 7) + 1, "+=")
            return true
        end
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 2), "+=")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.powers_in_nether_location_checker_near_nether_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.var_num(actor, "using_appropriate_matrix_crystal_for_dissipation") ~= 1 then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 4), "+=")
            return true
        end
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 1), "+=")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.powers_in_nether_location_checker_in_nether_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor }) then
            hooks.call("mom:psionic_learning.powers_in_nether_location_checker_in_nether_3", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.powers_in_nether_location_checker_near_nether_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob((helpers.vitamin(actor, "vitamin_psionic_drain") * 2) + 250, 1000) then
            hooks.call("mom:psionic_learning.powers_in_nether_location_checker_near_nether_3", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.powers_in_nether_location_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor }) then
            hooks.call("mom:psionic_learning.powers_in_nether_location_checker_near_nether_2", { actor = actor })
            return true
        end
        hooks.call("mom:psionic_learning.powers_in_nether_location_checker_in_nether_2", { actor = actor })
        return false
    end,
})

local function grant_metaphysics_xp(actor, mult, diff)
    local sg = helpers.safe_id("skill", "metaphysics")
    if actor and sg then
        local speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
        services.skills.set(actor, sg, {
            exercise_raw = math.floor(helpers.skill_exp(actor, "metaphysics", true) + (mult * diff * speed)),
        })
    end
end

hooks.define({
    id = "mom:psionic_learning.psionics_metaphysics_skill_exp_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and (p and p.success == false) then
            grant_metaphysics_xp(actor, 25, (p and p.difficulty) or 0)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.psionics_metaphysics_skill_exp_success",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and (p and p.success ~= false) then
            grant_metaphysics_xp(actor, 100, (p and p.difficulty) or 0)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.psionics_psi_neutralized_ends_all_powers",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local eff = p and p.effect or ""
        if eff == "effect_psi_neutralized" or eff == "effect_psi_turn_off_powers" then
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.remove_refugee_center_traitor_banished",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "remove_refugee_center_traitor_because_banished" }, "evac_center_19")
        return true
    end,
})

hooks.define({
    id = "mom:dreams_inventors.stare1_5",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if helpers.has_effect(actor, "effect_telepathic_psi_armor") or helpers.has_flag(actor, "TEEPSHIELD") then
            helpers.msg("You sense <npc_name> trying to enter your mind, but you repel it!", "warning", actor, target)
            return true
        end
        transition.call_eoc("EOC_STARE2", { actor = actor, target = target }, { optional = true })
        return false
    end,
})

hooks.define({
    id = "mom:dreams_inventors.stare1",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if helpers.has_worn_flag(actor, "MAGICAL_MIND_PROTECTION") then
            helpers.msg("You sense <npc_name> trying to enter your mind, but your magic protects you!", "warning", actor, target)
            return true
        end
        hooks.call("mom:dreams_inventors.stare1_5", { actor = actor, target = target })
        return false
    end,
})

hooks.define({
    id = "mom:refugee_factions.stare",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR") or helpers.has_flag(target, "DIMENSIONAL_ANCHOR") then
            helpers.msg("You feel a strange reverberation across your body.", "warning", actor, target)
            return true
        end
        hooks.call("mom:dreams_inventors.stare1", { actor = actor, target = target })
        return false
    end,
})

local function apply_nether_school_caster_boost(actor, amount)
    for i = 1, #psionics.ALL_SCHOOL_TRAITS do
        helpers.set_spell_adj(actor, "caster_level", psionics.ALL_SCHOOL_TRAITS[i], "", "", amount, "=")
    end
end

hooks.define({
    id = "mom:psionic_learning.you_are_in_nether_power_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, psionics.ALL_SCHOOL_TRAITS)
           and hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor }) then
            apply_nether_school_caster_boost(actor, 4)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.you_are_near_nether_power_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, psionics.ALL_SCHOOL_TRAITS)
           and hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor }) then
            apply_nether_school_caster_boost(actor, 2)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:refugee_factions.quietfarm_nearby_popup_welcome_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_clair_premonition") then
            helpers.notice("You arrive at the farmhouse, after what feels like an eternity.  It's not quite what you were expecting, but it's very peaceful.", actor)
            return true
        end
        helpers.notice("You arrive at the farmhouse, after what feels like an eternity.  Despite the peaceful surroundings, your sense of danger only grows.  Something is very wrong here.", actor)
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.pigeon_aura",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor ~= nil then
            helpers.adjust_vitamin(actor, "passenger_pigeon_aura", 400 + helpers.rand_int(0, 100), "+=")
            return true
        end
        return false
    end,
})
