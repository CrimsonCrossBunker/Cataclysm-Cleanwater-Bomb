-- Telepathy psionic powers, maintained channels, mesmerize, primal terror, morale, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local function has_species(creature, species_id)
    local sg = helpers.safe_id("species", species_id)
    if not (creature and sg) then
        return false
    end
    local r = services.creatures.has_species(creature, sg)
    return r.ok and r.value == true
end

local function telepath_shield_blocks(actor, caster, power_spell, power_knack)
    if helpers.has_flag(actor, "TEEP_IMMUNE") then
        return true
    end
    local caster_lvl = helpers.spell_level(caster, power_spell) + (power_knack and helpers.spell_level(caster, power_knack) or 0)
    if helpers.has_flag(actor, "TEEPSHIELD")
       and (helpers.spell_level(actor, "telepathic_shield") + helpers.spell_level(actor, "telepathic_shield_knack")) >= caster_lvl then
        return true
    end
    if helpers.has_flag(actor, "TEEPSHIELD") and helpers.has_worn_flag(actor, "PORTAL_PROOF") then
        return true
    end
    return false
end

hooks.define({
    id = "mom:telepathy.has_mind",
    kind = "query",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local who = helpers.resolve_target(p) or helpers.resolve_actor(p, false)
        if who == nil then
            return false
        end
        local psi_null = has_species(who, "PSI_NULL")
        local zomb = has_species(who, "ZOMBIE")
        local mind_ok = ((not psi_null) and helpers.has_flag(who, "HAS_MIND"))
            or ((not psi_null) and (not zomb) and helpers.has_flag(who, "HUMAN"))
            or (helpers.npc_snap(who) ~= nil)
        return mind_ok
            and (not helpers.has_effect(who, "eff_monster_immune_to_telepathy"))
            and (not helpers.has_flag(who, "TEEP_IMMUNE"))
    end,
})

hooks.define({
    id = "mom:telepathy.psychic_vampire_telepathy",
    kind = "action",
    params = { actor = "creature?", success = "bool?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "MOM_PSYCHIC_VAMPIRE")
           and (p and p.success == true)
           and (p and p.spell) == "telepathic_blast" then
            helpers.set_char_val_extra(actor, "focus", helpers.rand_int(0, 2) + 1, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.monster_apply_obscurity",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p)
        if not helpers.has_flag(actor, "TEEPSHIELD")
           and not helpers.has_flag(actor, "TEEP_IMMUNE")
           and not helpers.has_effect(actor, "eff_monster_immune_to_telepathy") then
            local dur = helpers.rand_float(205, 835)
            helpers.set_var(caster, "power_obscurity_duration", dur)
            helpers.add_effect(actor, "telepathic_ignorance", dur)
            helpers.add_effect(caster, "telepathic_ignorance_self", dur)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.powers_in_nether_check_telepathy_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_TELEPATHY")
    end,
})

hooks.define({
    id = "mom:telepathy.powers_in_nether_check_telepathy",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEPATH")
           and (p and p.school) == "TELEPATH"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:telepathy.powers_in_nether_check_telepathy_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.psionics_telepath_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "TELEPATH")
           and (p and p.school) == "TELEPATH"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_telepathy"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "nightmares", (1800 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "disrupted_sleep", (1800 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.reset_telepathic_stealing_timer",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "TELEPATH") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_RESET_TELEPATHIC_STEALING_TIMER", 1)
            end
            return false
        end
        if helpers.global_num("telepathically_stole_recently") >= 1 then
            helpers.set_global("telepathically_stole_recently", 0)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.teep_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "TELEPATH") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_TELEPATHY") then
            helpers.set_spell_adj(actor, "caster_level", "TELEPATH", "", "", 6, "=")
            local knacks = {
                "telepathic_shield_knack", "telepathic_mind_sense_knack",
                "telepathic_morale_knack", "telepathic_mesmerize_knack",
                "telepathic_blast_knack", "telepathic_animal_mind_control_knack",
                "telepathic_invisibility_knack", "telepathic_blast_radius_knack",
            }
            for i = 1, #knacks do
                helpers.set_spell_adj(actor, "caster_level", "", knacks[i], "", 6, "=")
            end
            return true
        end
        return false
    end,
})

local function apply_telepath_morale(actor)
    local lvl_main = helpers.spell_level(actor, "telepathic_morale")
    local lvl_knack = helpers.spell_level(actor, "telepathic_morale_knack")
    local mod = psionics.psionic_power_modifiers(actor)
    local lo = (((lvl_main + lvl_knack) * 381) + 981) * mod
    local hi = ((lvl_main * 899) + 2520) * mod
    local d1 = math.floor(helpers.rand_float(lo, hi))
    local d2 = math.floor(helpers.rand_float(lo, hi) / 2)
    helpers.add_morale(actor, "morale_telepathy", math.floor(((lvl_main + lvl_knack) + 10) * mod), 35, d1, d2)
end

local STANDARD_CHANNELED = {
    {
        effect = "effect_telepathic_learning_bonus",
        spell = "telepathic_concentration",
        low_mult = 132, low_base = 560, high_mult = 605, high_base = 1033,
        drain_hook = "mom:telepathy.telepath_concentration_drain",
        remove_hook = "mom:telepathy.telepath_remove_telepathic_concentration",
        init_hook = "mom:telepathy.telepath_concentration_initiate",
        start_msg = "Your vision narrows to what is directly in front of you as you concentrate.",
        add_before_maintenance = true,
        on_start = function(a)
            hooks.call("mom:vitakinesis.vitakin_remove_no_need_for_sleep", { actor = a })
        end,
    },
    {
        effect = "effect_telepath_sense_minds",
        spell = "telepathic_mind_sense",
        knack_spell = "telepathic_mind_sense_knack",
        low_mult = 26, low_base = 90, high_mult = 131, high_base = 600,
        drain_hook = "mom:telepathy.telepath_sense_minds_drain",
        remove_hook = "mom:telepathy.telepath_remove_sense_minds",
        init_hook = "mom:telepathy.telepath_sense_minds_initiate",
        start_msg = "You reach out with your powers, looking for nearby minds.",
    },
    {
        effect = "effect_telepathic_psi_armor",
        spell = "telepathic_shield",
        knack_spell = "telepathic_shield_knack",
        low_mult = 15, low_base = 180, high_mult = 36, high_base = 720,
        drain_hook = "mom:telepathy.telepath_shield_drain",
        remove_hook = "mom:telepathy.telepath_remove_telepathic_shield",
        init_hook = "mom:telepathy.telepath_shield_initiate",
        start_msg = "You begin shielding your thoughts.",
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
            return psionics.end_channeled_power(helpers.resolve_actor(p), { effect = spec.effect })
        end,
    })

    hooks.define({
        id = spec.init_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, spec.effect) then
                if spec.on_start then
                    spec.on_start(actor)
                end
                return psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    add_before_maintenance = spec.add_before_maintenance,
                    spell = spec.spell,
                    knack_spell = spec.knack_spell,
                    low_mult = spec.low_mult,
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
    id = "mom:telepathy.telepath_morale_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local ok = psionics.maintain_channeled_power(actor, {
            effect = "effect_telepathic_morale",
            spell = "telepathic_morale",
            knack_spell = "telepathic_morale_knack",
            low_mult = 381, low_base = 981, high_mult = 899, high_base = 2520,
            drain_hook = "mom:telepathy.telepath_morale_drain",
        })
        if ok then
            apply_telepath_morale(actor)
        end
        return ok
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_remove_telepathic_morale.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_effect(helpers.resolve_actor(p), "effect_telepathic_morale")
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_remove_telepathic_morale",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.end_channeled_power(helpers.resolve_actor(p), { effect = "effect_telepathic_morale" })
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_initiate_self",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_telepathic_morale") then
            return psionics.start_channeled_power(actor, {
                effect = "effect_telepathic_morale",
                message = "You begin to edit out your discouraging thoughts.",
                add_before_maintenance = true,
                spell = "telepathic_morale",
                knack_spell = "telepathic_morale_knack",
                low_mult = 381, low_base = 981, high_mult = 899, high_base = 2520,
                drain_hook = "mom:telepathy.telepath_morale_drain",
                on_start = apply_telepath_morale,
            })
        end
        hooks.call("mom:telepathy.telepath_remove_telepathic_morale", { actor = actor })
        return false
    end,
})

local function remove_mesmerism(p)
    local actor = helpers.resolve_actor(p)
    if helpers.has_effect(actor, "psi_stunned") and helpers.has_effect(actor, "effect_telepath_mesmerize_tracker") then
        helpers.remove_effect(actor, "effect_telepath_mesmerize_tracker")
        helpers.remove_effect(actor, "psi_stunned")
        return true
    end
    return false
end

hooks.define({
    id = "mom:telepathy.telepath_mesmerism_removal_character",
    kind = "action",
    params = { actor = "creature?" },
    run = remove_mesmerism,
})

hooks.define({
    id = "mom:telepathy.telepath_mesmerism_removal_monster",
    kind = "action",
    params = { actor = "creature?" },
    run = remove_mesmerism,
})

local function stun_mesmerized(actor, caster, msg_text)
    local dur = helpers.var_num(actor, "telepath_mesmerism_duration")
    helpers.add_effect(actor, "psi_stunned", dur)
    helpers.add_effect(actor, "effect_telepath_mesmerize_tracker", dur)
    helpers.msg(msg_text, "good", caster)
end

hooks.define({
    id = "mom:telepathy.telepath_mesmerize_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        local caster = helpers.resolve_target(p) or actor
        local cs = helpers.char_snap(actor)
        if cs ~= nil then
            local stat_sum = math.min((cs.stats and cs.stats.intelligence or 0) + (cs.stats and cs.stats.perception or 0), 30)
            local roll = stat_sum + (helpers.rand_int(0, 9) + 1) + (helpers.rand_int(0, 9) + 1)
            if not helpers.prob(roll, 40) then
                stun_mesmerized(actor, caster, "You mesmerize your target and they stand in a daze.")
            else
                helpers.msg("Your target resists the mesmerism!", "bad", caster)
            end
            return true
        end
        local alien = has_species(actor, "MIGO") or has_species(actor, "NETHER") or has_species(actor, "PLANT")
        local feral = has_species(actor, "FERAL")
        if alien then
            if helpers.prob(1, 2) then
                stun_mesmerized(actor, caster, "You mesmerize the alien creature and it stands in a daze.")
            else
                helpers.msg("Your target resists the mesmerism!", "bad", caster)
            end
        elseif feral then
            if helpers.prob(19, 20) then
                stun_mesmerized(actor, caster, "You mesmerize the feral human and they stand in a daze.")
            else
                helpers.msg("Your target resists the mesmerism!", "bad", caster)
            end
        else
            stun_mesmerized(actor, caster, "You mesmerize your target and they stand in a daze.")
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_mesmerize",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        local caster = helpers.resolve_target(p) or actor
        if actor and not telepath_shield_blocks(actor, caster, "telepathic_mesmerize", "telepathic_mesmerize_knack") then
            local cs = helpers.char_snap(caster)
            local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
            local lvl = helpers.spell_level(caster, "telepathic_mesmerize") + helpers.spell_level(caster, "telepathic_mesmerize_knack")
            local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
            helpers.set_var(actor, "telepathy_intelligence", intel)
            helpers.set_var(actor, "telepathy_mesmer_power_level", lvl)
            helpers.set_var(actor, "nether_attunement_telepathy_scaling", scale)
            helpers.set_var(actor, "telepath_mesmerism_duration", helpers.rand_float(((lvl * 2) + 8) * intel * scale, ((lvl * 5) + 20) * intel * scale))
            hooks.call("mom:telepathy.telepath_mesmerize_2", { actor = actor, target = caster })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_modify_monster_values_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        if not helpers.has_effect(actor, "effect_telepathic_psi_armor") then
            helpers.set_char_val_extra(actor, "anger", helpers.var_num(actor, "mood_stabilized_power_level") * 5, "-=")
            helpers.msg("You reach in and, with a deft touch, sooth your target's negative emotions.", "good", caster)
            helpers.add_effect(actor, "effect_telepath_mood_stabilization_attitude_modified", 300)
            return true
        end
        helpers.msg("You attempt to edit the target's mood, but your powers slam into a smooth, unyielding barrier and slide off.", "bad", caster)
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_modify_monster_values",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_telepath_mood_stabilization_attitude_modified") then
            hooks.call("mom:telepathy.telepath_morale_modify_monster_values_2", p)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_modify_npc_values_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        if not helpers.has_effect(actor, "effect_telepathic_psi_armor") then
            local npc_h = helpers.npc_snap(actor) and actor or caster
            local lvl = helpers.var_num(actor, "mood_stabilized_power_level")
            helpers.npc_mood_write(npc_h, "fear", math.max(-10, helpers.npc_mood_read(npc_h, "fear") - (lvl / 2)), "=")
            helpers.npc_mood_write(npc_h, "anger", math.max(-10, helpers.npc_mood_read(npc_h, "anger") - (lvl / 2)), "=")
            helpers.npc_mood_write(npc_h, "trust", math.min(20, helpers.npc_mood_read(npc_h, "trust") + (lvl / 4)), "=")
            helpers.msg("You reach in and, with a deft touch, sooth your target's negative emotions.", "good", caster)
            helpers.add_effect(actor, "effect_telepath_mood_stabilization_attitude_modified", 43200)
            return true
        end
        helpers.msg("You attempt to edit the target's mood, but your powers slam into a smooth, unyielding barrier and slide off.", "bad", caster)
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_modify_npc_values",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        if not helpers.has_effect(actor, "effect_telepath_mood_stabilization_attitude_modified") then
            hooks.call("mom:telepathy.telepath_morale_modify_npc_values_2", { actor = actor, target = caster })
            return true
        end
        helpers.msg("You don't want to risk affecting the target's mind too quickly, and withdraw.", "neutral", caster)
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_initiate_npc_check",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        local cs = helpers.char_snap(caster)
        local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
        local lvl = helpers.spell_level(caster, "telepathic_morale") + helpers.spell_level(caster, "telepathic_morale_knack")
        local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
        helpers.set_var(actor, "telepathy_intelligence", intel)
        helpers.set_var(actor, "telepathy_power_level", lvl)
        helpers.set_var(actor, "nether_attunement_telepathy_scaling", scale)
        helpers.set_var(actor, "mood_stabilized_power_level", lvl * intel * scale)
        if helpers.npc_snap(actor) ~= nil then
            hooks.call("mom:telepathy.telepath_morale_modify_npc_values", { actor = actor, target = caster })
            return true
        end
        hooks.call("mom:telepathy.telepath_morale_modify_monster_values", { actor = actor, target = caster })
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_morale_initiate",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.is_avatar(actor) then
            hooks.call("mom:telepathy.telepath_morale_initiate_self", { actor = actor })
            return true
        end
        hooks.call("mom:telepathy.telepath_morale_initiate_npc_check", p)
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_network_ally_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if services.npcs.count_allies(false) >= 1 then
            helpers.cast_spell(actor, "telepathic_network_real", false, {
                hit_self = true,
                message = helpers.expand_text("You now have an instinctive awareness of your allies, and they of you.", actor),
            })
            return true
        end
        helpers.msg("With no nearby allies, there is no one to network with.", "bad", actor)
        return false
    end,
})

local function clear_obscurity(p)
    local actor = helpers.resolve_actor(p)
    local target = helpers.resolve_target(p)
    if target ~= nil then
        if helpers.has_effect(actor, "telepathic_ignorance") and helpers.has_effect(target, "telepathic_ignorance_self") then
            helpers.remove_effect(actor, "telepathic_ignorance")
        end
        return true
    end
    return false
end

hooks.define({
    id = "mom:telepathy.telepath_obscurity_removal_character",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = clear_obscurity,
})

hooks.define({
    id = "mom:telepathy.telepath_obscurity_removal_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = clear_obscurity,
})

hooks.define({
    id = "mom:telepathy.telepath_primal_terror_attitude_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        local lvl = helpers.var_num(actor, "telepathy_power_level")
        if helpers.npc_snap(actor) ~= nil then
            local npc_h = actor
            helpers.npc_mood_write(npc_h, "fear", lvl / 2, "+=")
            helpers.add_effect(actor, "effect_telepath_primal_terror_attitude_modified", 3600)
            return true
        end
        helpers.set_char_val_extra(actor, "morale", lvl * 5, "-=")
        helpers.add_effect(actor, "effect_telepath_primal_terror_attitude_modified", 3600)
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_primal_terror_attitude",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_telepath_primal_terror_attitude_modified") then
            hooks.call("mom:telepathy.telepath_primal_terror_attitude_2", p)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telepathy.telepath_primal_terror",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        local caster = helpers.resolve_target(p) or actor
        if actor and not telepath_shield_blocks(actor, caster, "telepathic_fear", nil) then
            local cs = helpers.char_snap(caster)
            local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
            local lvl = helpers.spell_level(caster, "telepathic_fear")
            local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
            helpers.set_var(actor, "telepathy_intelligence", intel)
            helpers.set_var(actor, "telepathy_power_level", lvl)
            helpers.set_var(actor, "nether_attunement_telepathy_scaling", scale)
            local stun_lo = ((((lvl * 0.25) * 6) / ((lvl * 0.25) + 3)) * intel) * scale
            local stun_hi = ((((lvl * 0.25) * 10) / ((lvl * 0.25) + 3)) * intel) * scale
            helpers.add_effect(actor, "psi_stunned", helpers.rand_float(stun_lo, stun_hi))
            helpers.add_effect(actor, "effect_telepathic_primal_terror", helpers.rand_float(((lvl * 0.75) + 2) * intel * scale, ((lvl * 1.75) + 5) * intel * scale))
            hooks.call("mom:telepathy.telepath_primal_terror_attitude", { actor = actor, target = caster })
            return true
        end
        return false
    end,
})
