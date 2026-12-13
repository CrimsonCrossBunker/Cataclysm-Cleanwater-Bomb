-- Monster special-attack predicates, on-hit handlers, and death handlers for MindOverMatter.

local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local helpers = require("logic.shared.helpers")

local function actor_has_no_psionics(attacker)
    return helpers.has_flag(attacker, "NO_PSIONICS")
end

local function target_has_telekin_shield(target)
    return helpers.has_flag(target, "TELEKIN_SHIELD")
end

local function is_driving(target)
    local cs = helpers.char_snap(target)
    return (cs and cs.movement and cs.movement.driving) == true
end

local function chebyshev_dist(a, b)
    local p1 = helpers.creature_pos(a)
    local p2 = helpers.creature_pos(b)
    if not p1 or not p2 then
        return 0
    end
    return math.max(math.abs((p1.x or 0) - (p2.x or 0)), math.abs((p1.y or 0) - (p2.y or 0)))
end

local function register_when(handler_id, pred)
    require("ccb").runtime.handler(handler_id, function(payload)
        local attacker = payload and payload.attacker or nil
        local target = payload and payload.target or nil
        return pred(attacker, target) == true
    end)
end

local function register_hit(handler_id, hook_id)
    require("ccb").runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.attacker or nil,
            target = payload and payload.target or nil,
            damage = payload and payload.total_damage or 0,
        })
    end)
end

register_when("mon_when_shared_attacks_vitakinetic_ligma_infection", function(attacker)
    return not actor_has_no_psionics(attacker)
end)

register_when("mon_when_transcendant_alpha_psion_attacks_transcendant_alpha_weapon", function(attacker)
    return transition.test_eoc("is_disarmed", { actor = attacker }) == true
        and helpers.has_effect(attacker, "effect_psi_biokin3_hurricane_blows")
end)

register_when("mon_when_transcendant_alpha_psion_attacks_smash_effect_effect_psi", function(attacker, target)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_psi_biokin3_hurricane_blows")
        and not target_has_telekin_shield(target)
end)

register_when("mon_when_transcendant_alpha_psion_attacks_bio_op_takedown_effect_effect", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_psi_biokin3_hurricane_blows")
end)

register_when("mon_when_transcendant_alpha_psion_attacks_psi_transcendant_alpha_3", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_hardened_skin")
        and not helpers.has_effect(attacker, "effect_psi_biokin3_hurricane_blows")
end)

register_when("mon_when_transcendant_alpha_psion_attacks_psi_transcendant_alpha_5", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_heightened_reflex_enhanced")
end)

register_when("mon_when_transcendant_alpha_psion_attacks_psi_transcendant_alpha", function(attacker, target)
    return not actor_has_no_psionics(attacker)
        and not target_has_telekin_shield(target)
end)

register_when("mon_when_transcendant_alpha_psion_attacks_psi_transcendant_alpha_2", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_momentum_alteration")
end)

register_when("mon_when_transcendant_alpha_psion_attacks_psi_transcendant_alpha_4", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_inertial_barrier")
end)

register_when("mon_when_shared_attacks_psi_transcendant_alpha_regeneration_effect", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_feral_regeneration")
end)

register_when("mon_when_feral_human_telekin3_attacks_smash", function(attacker, target)
    return not actor_has_no_psionics(attacker)
        and not target_has_telekin_shield(target)
        and not helpers.has_flag(target, "TELEKIN_PUSH_PULL_IMMUNE")
end)

register_when("mon_when_feral_human_telekin3_attacks_psi_telekin3_inertial_barrier", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_inertial_barrier_improved")
end)

register_when("mon_when_feral_human_telekin3_attacks_psi_telekin3_aegis_effect_effect", function(attacker, target)
    return not actor_has_no_psionics(attacker)
        and is_driving(target)
        and not helpers.has_effect(attacker, "effect_monster_aegis_limiter")
end)

register_when("mon_when_feral_human_porter2_attacks_psi_teleport3_pipe_warped_is", function(attacker, target)
    return transition.test_eoc("is_disarmed", { actor = attacker }) == true
        and not actor_has_no_psionics(attacker)
        and helpers.has_effect(attacker, "effect_monster_warped_strikes")
        and chebyshev_dist(attacker, target) > 1
end)

register_when("mon_when_feral_human_porter_attacks_psi_porter2_reactive_displacement", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_teleport_reactive_displacement_monster")
end)

register_when("mon_when_feral_human_porter_attacks_psi_porter3_warped_strikes_effect", function(attacker)
    return not actor_has_no_psionics(attacker)
        and not helpers.has_effect(attacker, "effect_monster_warped_strikes")
end)

register_when("mon_when_feral_human_porter3_attacks_psi_teleport3_warped_effect_effect", function(attacker, target)
    return not actor_has_no_psionics(attacker)
        and helpers.has_effect(attacker, "effect_monster_warped_strikes")
        and chebyshev_dist(attacker, target) > 1
end)

register_when("mon_when_shared_attacks_hound_tindalos_maintain_speed_effect_effect", function(attacker, target)
    return helpers.has_effect(target, "effect_teleport_stride")
        and not helpers.has_effect(attacker, "effect_hound_extended_speed_bonus")
end)

register_when("mon_when_shared_attacks_hound_tindalos_lose_speed_effect_effect", function(attacker, target)
    return not helpers.has_effect(target, "effect_teleport_stride")
        and helpers.has_effect(attacker, "effect_hound_extended_speed_bonus")
end)

register_hit("mon_hit_feral_human_vita2_attacks_vitakinetic_ligma_infection_feral", "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma")
register_hit("mon_hit_feral_human_vita3_attacks_vitakinetic_ligma_infection_feral", "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma_extreme")
register_hit("mon_hit_shared_attacks_amalgamation_vitakinetic_debuff_feral_vitakin2", "mom:vitakinesis.feral_vitakin2_enervating_touch")
register_hit("mon_hit_feral_human_porter_attacks_teleport_touch_feral_teleporter", "mom:teleportation_powers.feral_teleporter_teleportion_touch")
register_hit("mon_hit_feral_human_vita_attacks_vitakinetic_weakness_feral_vitakin1", "mom:vitakinesis.feral_vitakin1_enervating_touch")
register_hit("mon_hit_feral_human_vita3_attacks_vitakinetic_weakness_feral_vitakin3", "mom:vitakinesis.feral_vitakin3_enervating_touch")
register_hit("mon_hit_feral_human_vita3_attacks_vitakinetic_degeneration_3_vitakin", "mom:vitakinesis.vitakin_feral_vita3_degenerating_touch")
register_hit("mon_hit_shared_attacks_hound_tindalos_maintain_speed_mom_hound_speed", "mom:psionic_learning.hound_speed_adjustment")

require("ccb").runtime.handler("mon_die_feral_human_vita3_outcome_vitakin3_death_effect", function(payload)
    hooks.call("mom:vitakinesis.vitakin3_death_effect", {
        actor = payload and payload.monster or nil,
        target = payload and payload.killer or nil,
    })
end)
