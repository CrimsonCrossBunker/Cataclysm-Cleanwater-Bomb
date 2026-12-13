-- Psionic environmental triggers, monster/cross-mod interaction hooks, assassins, and skill XP.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local MONSTER_PSI_EFFECTS = {
    "effect_monster_hardened_skin",
    "effect_monster_heightened_reflex",
    "effect_monster_heightened_reflex_enhanced",
    "effect_psi_biokin3_hurricane_blows",
    "effect_feral_heightened_senses",
    "effect_feral_heightened_senses_2",
    "effect_feral_combat_sense_2",
    "effect_feral_combat_sense_3",
    "effect_feral_heightened_senses_3",
    "effect_feral_regeneration",
    "effect_pattern_screamer_rock_thrower",
    "effect_monster_neuro_acceleration",
    "effect_monster_neuro_acceleration_enhanced",
    "effect_monster_pyrokinetic_fire_immunity",
    "effect_monster_momentum_alteration",
    "effect_monster_inertial_barrier",
    "effect_monster_inertial_barrier_improved",
    "effect_telepath_network_monster_effect",
}

local SAFE_LOCATION_IDS_8 = {
    { id = "godco_enter", radius = 8 },
    { id = "evac_center_18", radius = 4 },
    { id = "pagan_cult_enter", radius = 4 },
    { id = "lumbermill_0_0_ocu", radius = 4 },
    { id = "smallscrapyard_ocu", radius = 4 },
}

local SAFE_LOCATION_IDS_4 = {
    { id = "godco_enter", radius = 4 },
    { id = "evac_center_18", radius = 4 },
    { id = "pagan_cult_enter", radius = 4 },
    { id = "lumbermill_0_0_ocu", radius = 4 },
    { id = "smallscrapyard_ocu", radius = 4 },
}

local function spawn_bandit_assassins(actor, count, min_r, max_r)
    for _ = 1, count do
        helpers.spawn_npc(
            actor,
            "hells_raiders_assassin",
            { min_radius = min_r, max_radius = max_r, outdoor_only = false },
            "A rough-looking person steps out of hiding and begins rapidly approaching you."
        )
    end
    helpers.set_var(actor, "bandit_assassins_sent", helpers.var_num(actor, "bandit_assassins_sent") + 1)
    return true
end

local function spawn_old_guard_assassins(actor, min_r, max_r)
    for _ = 1, 2 do
        helpers.spawn_npc(
            actor,
            "old_guard_assassin",
            { min_radius = min_r, max_radius = max_r, outdoor_only = false },
            "A professional-looking individual steps out of hiding and begins rapidly approaching you."
        )
    end
    helpers.set_var(actor, "government_assassins_sent", helpers.var_num(actor, "government_assassins_sent") + 2)
    return true
end

local function schedule_assassin_far(actor, far_hook)
    local danger = helpers.spell_level(actor, "clair_danger_sense") + helpers.spell_level(actor, "clair_danger_sense_knack")
    local hostile = helpers.spell_level(actor, "clair_sense_hostile_creatures")
    local target_opt = actor and { scope = "character", actor = actor } or nil
    if helpers.has_effect(actor, "effect_clair_premonition") and helpers.has_effect(actor, "effect_clair_sense_hostile_creatures") then
        hooks.schedule(math.floor((danger * 4) + (hostile * 8) + 5), far_hook, { actor = actor }, target_opt)
    end
    if helpers.has_effect(actor, "effect_clair_premonition") then
        hooks.schedule(math.floor((danger * 4) + 5), far_hook, { actor = actor }, target_opt)
    else
        hooks.schedule(math.floor((hostile * 8) + 5), far_hook, { actor = actor }, target_opt)
    end
end

local function run_assassin_premonition(actor, msg, far_hook, near_hook)
    if helpers.has_effect(actor, "effect_clair_premonition") or helpers.has_effect(actor, "effect_clair_sense_hostile_creatures") then
        helpers.notice(msg, actor)
        schedule_assassin_far(actor, far_hook)
        return true
    end
    hooks.call(near_hook, { actor = actor })
    return false
end

local function can_send_assassins(actor, spec)
    local rep = helpers.faction_rep(spec.faction, "likes")
    if not (rep < spec.likes_lt and (spec.likes_gt == nil or rep > spec.likes_gt)) then
        return false
    end
    if helpers.var_num(actor, spec.sent_var) > spec.max_sent or helpers.days_since_cataclysm() < spec.min_days then
        return false
    end
    local w = services.weather.current()
    if w and w.weather and w.weather.value == "portal_storm" then
        return false
    end
    for i = 1, #spec.safe_locs do
        local loc = spec.safe_locs[i]
        if helpers.near_om_loc(actor, loc.id, loc.radius) then
            return false
        end
    end
    return true
end

hooks.define({
    id = "mom:psionic_learning.defense_mode_wave_control_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local spawn = helpers.get_global_tripoint("your_spawnpoint")
        if spawn then
            helpers.teleport(actor, spawn)
        end
        helpers.set_global("wave_number", helpers.global_num("wave_number") + 1)
        helpers.msg("Welcome to wave <global_val:wave_number>!", "bad", actor)
        if hooks.provider_info("defense_mode:defense_waves.wave_special_decider") then
            hooks.call("defense_mode:defense_waves.wave_special_decider", { actor = actor })
        else
            transition.call_eoc("DEFENSE_MODE_WAVE_SPECIAL_DECIDER", { actor = actor }, { optional = true })
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.defense_mode_wave_control_premenition",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local lvl = helpers.spell_level(actor, "clair_danger_sense")
        if lvl >= 1 then
            helpers.notice("You feel a multitude of foes coming for you, bleary-eyed and full of bloodlust.  Steel yourself, for the horde is coming.", actor)
            hooks.schedule(
                math.floor((lvl * 4) + 5),
                "mom:psionic_learning.defense_mode_wave_control_actual",
                { actor = actor },
                actor and { scope = "character", actor = actor } or nil
            )
            return true
        end
        hooks.call("mom:psionic_learning.defense_mode_wave_control_actual", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.defense_mode_bandit_attack_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _ = 1, 5 do
            helpers.spawn_npc(actor, "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.defense_mode_random_npc_robber_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.spawn_npc(actor, "random_survivor_nefarious", { min_radius = 15, max_radius = 40, outdoor_only = true }, nil)
        return true
    end,
})

for _, n in ipairs({ 1, 2, 3 }) do
    hooks.define({
        id = "mom:psionic_learning.bandit_assassin_" .. n .. "_actual_far",
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return spawn_bandit_assassins(helpers.resolve_actor(p), n, 25, 40)
        end,
    })
    hooks.define({
        id = "mom:psionic_learning.bandit_assassin_" .. n .. "_actual_near",
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return spawn_bandit_assassins(helpers.resolve_actor(p), n, 15, 25)
        end,
    })
end

hooks.define({
    id = "mom:psionic_learning.bandit_assassin_1_premonition",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_assassin_premonition(
            helpers.resolve_actor(p),
            "You feel hostile eyes watching you and rapidly getting closer.  Someone has it in for you.",
            "mom:psionic_learning.bandit_assassin_1_actual_far",
            "mom:psionic_learning.bandit_assassin_1_actual_near"
        )
    end,
})

hooks.define({
    id = "mom:psionic_learning.bandit_assassin_2_premonition",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_assassin_premonition(
            helpers.resolve_actor(p),
            "You feel hostile eyes watching you and rapidly getting closer.  Someone has it in for you.",
            "mom:psionic_learning.bandit_assassin_2_actual_far",
            "mom:psionic_learning.bandit_assassin_2_actual_near"
        )
    end,
})

hooks.define({
    id = "mom:psionic_learning.bandit_assassin_3_premonition",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_assassin_premonition(
            helpers.resolve_actor(p),
            "You feel several sets of hostile eyes watching you and rapidly getting closer.  Someone has it in for you.",
            "mom:psionic_learning.bandit_assassin_3_actual_far",
            "mom:psionic_learning.bandit_assassin_3_actual_near"
        )
    end,
})

local ASSASSIN_SPECS = {
    {
        hook = "mom:refugee_factions.bandit_assassin",
        premonition = "mom:psionic_learning.bandit_assassin_1_premonition",
        faction = "hells_raiders",
        likes_lt = -40,
        likes_gt = -60,
        sent_var = "bandit_assassins_sent",
        max_sent = 10,
        min_days = 9,
        safe_locs = SAFE_LOCATION_IDS_8,
    },
    {
        hook = "mom:refugee_factions.bandit_assassin_2",
        premonition = "mom:psionic_learning.bandit_assassin_2_premonition",
        faction = "hells_raiders",
        likes_lt = -60,
        likes_gt = -90,
        sent_var = "bandit_assassins_sent",
        max_sent = 10,
        min_days = 15,
        safe_locs = SAFE_LOCATION_IDS_8,
    },
    {
        hook = "mom:refugee_factions.bandit_assassin_3",
        premonition = "mom:psionic_learning.bandit_assassin_3_premonition",
        faction = "hells_raiders",
        likes_lt = -90,
        likes_gt = nil,
        sent_var = "bandit_assassins_sent",
        max_sent = 10,
        min_days = 21,
        safe_locs = SAFE_LOCATION_IDS_4,
    },
    {
        hook = "mom:refugee_factions.old_guard_assassin",
        premonition = "mom:psionic_learning.old_guard_assassin_premonition",
        faction = "old_guard",
        likes_lt = -45,
        likes_gt = nil,
        sent_var = "government_assassins_sent",
        max_sent = 6,
        min_days = 9,
        safe_locs = SAFE_LOCATION_IDS_8,
    },
}

hooks.define({
    id = "mom:psionic_learning.old_guard_assassin_actual_far",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return spawn_old_guard_assassins(helpers.resolve_actor(p), 25, 40)
    end,
})

hooks.define({
    id = "mom:psionic_learning.old_guard_assassin_actual_near",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return spawn_old_guard_assassins(helpers.resolve_actor(p), 15, 25)
    end,
})

hooks.define({
    id = "mom:psionic_learning.old_guard_assassin_premonition",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_assassin_premonition(
            helpers.resolve_actor(p),
            "You feel several sets of hostile eyes watching you and rapidly getting closer.  Someone has it in for you.",
            "mom:psionic_learning.old_guard_assassin_actual_far",
            "mom:psionic_learning.old_guard_assassin_actual_near"
        )
    end,
})

for i = 1, #ASSASSIN_SPECS do
    local spec = ASSASSIN_SPECS[i]
    hooks.define({
        id = spec.hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if can_send_assassins(actor, spec) then
                hooks.call(spec.premonition, { actor = actor })
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:psionic_learning.monster_maintaining_psi_power",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for i = 1, #MONSTER_PSI_EFFECTS do
            if helpers.has_effect(actor, MONSTER_PSI_EFFECTS[i]) then
                return true
            end
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.drinking_nether_water_nightmares_gain",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_black_nether_water_disease" then
            helpers.add_effect(actor, "effect_black_nether_water_nightmares", 86400)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.drinking_nether_water_nightmares_occur",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_black_nether_water_nightmares") and helpers.prob(1, 4) then
            services.messages.add(services.snippets.native_random("black_nether_water_nightmares") or "", "bad")
            local mgid = helpers.safe_id("morale", "morale_nightmare")
            if actor and mgid then
                services.morale.add(actor, mgid, helpers.rand_int(-30, -15), -30, {
                    duration = services.time.duration(1, "hour"),
                    decay_start = services.time.duration(30, "minute"),
                })
            end
            helpers.remove_effect(actor, "effect_black_nether_water_nightmares")
            return true
        end
        helpers.remove_effect(actor, "effect_black_nether_water_nightmares")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.electronkinetic_monster_power_draining_character_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(1, 3) then
            hooks.call("mom:electrokinesis.electronkinetic_monster_power_draining_electrokinetic_check", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.electronkinetic_monster_power_draining_inv_result",
    kind = "action",
    params = { target_item = "item?", target = "item?" },
    run = function(p)
        local item = helpers.resolve_item(p)
        if item then
            helpers.set_bionic_power(item, helpers.rand_int(0, 200) + 50, "-=")
        end
        return true
    end,
})

hooks.define({
    id = "mom:psionic_learning.electronkinetic_monster_power_draining_monster_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(1, 3) and helpers.has_flag(actor, "ELECTRIC") then
            helpers.cast_spell(actor, "electrokinetic_power_draining_electric_monster", false, nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.electronkinetic_monster_power_draining",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor ~= nil and helpers.char_snap(actor) ~= nil then
            hooks.call("mom:psionic_learning.electronkinetic_monster_power_draining_character_check", { actor = actor })
            return true
        end
        hooks.call("mom:psionic_learning.electronkinetic_monster_power_draining_monster_check", { actor = actor or helpers.resolve_actor(p) })
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.fear_paralyze1",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if not helpers.has_effect(actor, "effect_telepathic_psi_armor") then
            transition.call_eoc("EOC_FEAR_PARALYZE2", { actor = actor, target = target }, { optional = true })
            return true
        end
        helpers.msg("Some <npc_name> tries to intrude into your thoughts, but your telepathic shield reflects it!", "warning", actor, target)
        return false
    end,
})

hooks.define({
    id = "mom:refugee_factions.fear_paralyze",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "fearparalyze") then
            hooks.call("mom:psionic_learning.fear_paralyze1", { actor = actor, target = helpers.resolve_target(p) })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_learning.interstice_mom_physiology_reduces_power_cost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "INTERSTICE_PHYSIOLOGY") then
            helpers.set_spell_adj(actor, "cost", "", "", "", -0.9, "=")
            return true
        end
        return false
    end,
})

local PRE_DISEASE_SPECS = {
    {
        hook = "mom:psionic_learning.mindovermatter_pre_cold_to_cold",
        pre = "pre_cold",
        remove_other = nil,
        eff = "cold",
        bp = nil,
        dur_fn = function() return helpers.rand_float(86400, 1209600) end,
    },
    {
        hook = "mom:psionic_learning.mindovermatter_pre_conjunctivitis_bacterial_to_conjunctivitis_bacterial",
        pre = "pre_conjunctivitis_bacterial",
        remove_other = "pre_conjunctivitis_viral",
        eff = "conjunctivitis_bacterial",
        bp = "eyes",
        dur_fn = function() return helpers.rand_int(0, 259200) + 432000 end,
    },
    {
        hook = "mom:psionic_learning.mindovermatter_pre_conjunctivitis_viral_to_conjunctivitis_viral",
        pre = "pre_conjunctivitis_viral",
        remove_other = "pre_conjunctivitis_bacterial",
        eff = "conjunctivitis_viral",
        bp = "eyes",
        dur_fn = function() return helpers.rand_int(0, 259200) + 432000 end,
    },
    {
        hook = "mom:psionic_learning.mindovermatter_pre_flu_to_flu",
        pre = "pre_flu",
        remove_other = nil,
        eff = "flu",
        bp = nil,
        dur_fn = function() return helpers.rand_float(259200, 864000) end,
    },
}

for i = 1, #PRE_DISEASE_SPECS do
    local spec = PRE_DISEASE_SPECS[i]
    hooks.define({
        id = spec.hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.has_effect(actor, spec.pre) then
                helpers.remove_effect(actor, spec.pre)
                if spec.remove_other then
                    helpers.remove_effect(actor, spec.remove_other)
                end
                helpers.add_effect(actor, spec.eff, spec.dur_fn(), spec.bp)
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:psionic_learning.mom_dimensional_anchor_will_cancel_powers_escalating_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR")
           and helpers.has_effect(actor, "effect_mom_dimensionally_anchored_eventually_cancel_concentration") then
            local inten = helpers.effect_intensity(actor, "effect_mom_dimensionally_anchored_eventually_cancel_concentration")
            if helpers.prob(inten, 100) then
                helpers.remove_effect(actor, "effect_mom_dimensionally_anchored_eventually_cancel_concentration")
                hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            else
                hooks.schedule(
                    1,
                    "mom:psionic_learning.mom_dimensional_anchor_will_cancel_powers_escalating_checker",
                    { actor = actor },
                    actor and { scope = "character", actor = actor } or nil
                )
            end
            return true
        end
        return false
    end,
})

