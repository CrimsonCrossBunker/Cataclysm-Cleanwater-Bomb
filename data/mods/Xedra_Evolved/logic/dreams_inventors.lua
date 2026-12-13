local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local BANNED_DREAM_MAGIC_TRAITS = {
    "CHANGELING_MAGIC", "NATIVE_SHAPESHIFTER", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT",
    "LILIN_TRAITS", "GRACKEN", "ARVORE", "IERDE", "HOMULLUS",
    "SALAMANDER", "SYLPH", "UNDINE", "VAMPIRE",
}

local DREAM_SCHOOLS = {
    EATER = true, DREAMER = true, DREAMSMITH = true, INVENTOR = true,
    IERDE = true, HOMULLUS = true, SALAMANDER = true, UNDINE = true,
    SYLPH = true, VAMPIRE = true,
}

local NETHER_SPECIES = { "NETHER", "ABERRATION", "NETHER_EMANATION", "HORROR" }

local NON_DREAMER_WAKE_TRAITS = {
    "VAMPIRE4", "LILIN_TRAITS", "IERDE", "ARVORE", "SALAMANDER", "UNDINE", "SYLPH",
    "HOMULLUS", "THRESH_FAIR_FOLK_COMMONER_POOKA", "THRESH_FAIR_FOLK_COMMONER_BROWNIE",
    "THRESH_FAIR_FOLK_COMMONER_TROW", "THRESH_FAIR_FOLK_COMMONER_SELKIE",
    "THRESH_FAIR_FOLK_NOBLE", "GRACKEN",
}

local function resolve_dream_outcome(actor, grant_mana)
    local is_good = services.random.native_probability(1, 2)
        or core.has_effect(actor, "effect_hedge_no_nightmares")
    if is_good then
        core.msg("You have a good dream.", "neutral", actor)
        services.messages.add(services.snippets.native_random("XE_SWEET_DREAMS") or "", "good")
        local mg = core.safe_id("morale", "morale_sweet_dreams")
        if actor and mg then
            services.morale.add(actor, mg, core.rand_int(15, 40), 40, {
                duration = services.time.duration(1, "hour"),
                decay_start = services.time.duration(30, "minute"),
            })
        end
        core.set_global("dream_counter", 1)
        if grant_mana then
            core.cast_spell(actor, "dream_mana_gain", false)
        end
        hooks.schedule(1, "dda:character_needs.reset_dream_counter")
        return true
    end
    core.msg("You have a bad dream.", "neutral", actor)
    services.messages.add(services.snippets.native_random("XE_BAD_DREAMS") or "", "bad")
    local mg = core.safe_id("morale", "morale_nightmare")
    if actor and mg then
        services.morale.add(actor, mg, core.rand_int(-40, -15), -40, {
            duration = services.time.duration(1, "hour"),
            decay_start = services.time.duration(30, "minute"),
        })
    end
    core.set_global("dream_counter", 1)
    if grant_mana then
        core.cast_spell(actor, "nightmare_mana_gain", false)
    end
    hooks.schedule(1, "dda:character_needs.reset_dream_counter")
    return false
end

local function is_nether_target(target)
    for _, sp in ipairs(NETHER_SPECIES) do
        if core.has_species(target, sp) then
            return true
        end
    end
    return false
end

hooks.define({
    id = "xedra:dreams_inventors.blessed_weapon_attacks_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        local matched = is_nether_target(target)
        if matched then
            local pos = core.creature_pos(target)
            if pos then
                core.cast_spell(actor, "hedge_blessed_weapon_nether_damage", false, { target = pos })
            end
        end
        hooks.call("xedra:hedge_magic.hedge_blessed_weapon_lose_charm", { actor = actor })
        return matched
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.blessed_weapon_attacks",
    kind = "action",
    params = { actor = "creature?", target = "creature?", hits = "number?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local hits = (type(p) == "table" and tonumber(p.hits)) or 0
        if core.wielded_has_flag(actor, "BLESSED_WEAPON") and hits ~= 0 then
            hooks.call("xedra:dreams_inventors.blessed_weapon_attacks_2", {
                actor = actor,
                target = core.resolve_target(p),
            })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.banned_dream_magic_traits",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return not core.has_any_trait(core.resolve_actor(p), BANNED_DREAM_MAGIC_TRAITS)
    end,
})

local ARTIFACT_FAIL_MSGS = {
    [0] = "Your impatience is apparently a defining feature.  You're going to need a lot more time connecting with the universe to make this happen.",
    [150] = "You try to connect the item with another dimension, but everything goes wrong from the very beginning.  You feel you need much more patience to finish this.",
    [300] = "You try to connect the item with another dimension, but something interrupts you in the middle of your attempt.  You need just a bit more time to make this work.",
    [450] = "You try to connect the item with another dimension, but in the end it fails.  It was close though, so you think you need to try it again tomorrow.",
}

hooks.define({
    id = "xedra:dreams_inventors.dreamer_artifact_fail_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local msg = ARTIFACT_FAIL_MSGS[core.vitamin(actor, "dreamer_vit")]
        if msg then
            core.msg(msg, "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreamer_artifact_spawn",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.vitamin(core.resolve_actor(p), "dreamer_vit") >= 600
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.vitamin(actor, "dreamer_vit") >= 600 then
            core.spawn_item(actor, "dreamer_artifact", 1, true, false, nil)
            core.adjust_vitamin(actor, "dreamer_vit", 600, "-=")
            core.msg("You pull your power into this world, and something outside of it places an object in your hand.", "info", actor)
            return true
        end
        hooks.call("xedra:dreams_inventors.dreamer_artifact_fail_message", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_deduction_skill_exp",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local school = type(p) == "table" and p.school or nil
        if core.has_any_trait(actor, { "EATER", "DREAMER", "DREAMSMITH", "INVENTOR", "IERDE", "HOMULLUS", "SALAMANDER", "UNDINE", "SYLPH" })
            and school and DREAM_SCHOOLS[school]
        then
            local sg = core.safe_id("skill", "deduction")
            if actor and sg then
                local speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
                services.skills.set(actor, sg, {
                    exercise_raw = math.floor(core.skill_exp(actor, "deduction", true) + (250 * speed)),
                })
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_or_nightmares_edge_cases",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "VAMPIRE4") or core.has_trait_bool(actor, "LILIN_TRAITS") then
            hooks.call("xedra:lilin_werewolf.dreams_or_nightmares_vamps_and_lilin", { actor = actor })
            return true
        end
        hooks.call("xedra:changeling_folk.dreams_or_nightmares_gracken_and_fae", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_or_nightmares_mana",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return resolve_dream_outcome(core.resolve_actor(p), true)
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_or_nightmares_no_mana",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return resolve_dream_outcome(core.resolve_actor(p), false)
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_or_nightmares_mana_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "DREAMER") or core.has_trait_bool(actor, "EATER") then
            hooks.call("xedra:dreams_inventors.dreams_or_nightmares_mana", { actor = actor })
            return true
        end
        hooks.call("xedra:dreams_inventors.dreams_or_nightmares_no_mana", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.dreams_and_nightmares",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("dream_counter") == 0 and not core.has_any_trait(actor, NON_DREAMER_WAKE_TRAITS) then
            hooks.call("xedra:dreams_inventors.dreams_or_nightmares_edge_cases", { actor = actor })
            return true
        end
        hooks.call("xedra:dreams_inventors.dreams_or_nightmares_mana_2", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.eater_check",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return core.spell_count(actor, "EATER") >= 6 and not core.has_trait_bool(actor, "EATER_SIXTH_SENSE")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.spell_count(actor, "EATER") >= 6 and not core.has_trait_bool(actor, "EATER_SIXTH_SENSE") then
            core.msg("You suddenly realize that your ability to sense the unnatural has expanded to a level beyond those of the normal five senses.", "good", actor)
            core.grant_trait(actor, "EATER_SIXTH_SENSE")
            return true
        end
        return false
    end,
})

local DROSS_FUN_SPECS = {
    { id = "xedra:dreams_inventors.eater_dross_fun_1", bonus = 1, dur = 7200, decay = 3600 },
    { id = "xedra:dreams_inventors.eater_dross_fun_2", bonus = 10, dur = 72000, decay = 36000 },
    { id = "xedra:dreams_inventors.eater_dross_fun_3", bonus = 100, dur = 432000, decay = 216000 },
}

for _, spec in ipairs(DROSS_FUN_SPECS) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            core.add_morale(core.resolve_actor(p), "morale_ate_dross", spec.bonus, 200, spec.dur, spec.decay)
            return true
        end,
    })
end

hooks.define({
    id = "xedra:dreams_inventors.gear_inventor_items",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local target_item = (type(p) == "table" and p.item) or core.resolve_target(p)
        core.add_effect(target_item, "effect_weird_equipment", 300)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.generate_accelerated_time_continue",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_xedra_dreamer_generate_accelerated_time") and core.mana(actor, "current") >= 200 then
            if actor then
                services.spells.set_mana_raw(actor, math.floor(core.mana(actor, "current") - 200))
            end
            core.msg("The grayscale starts to recede from your vision before it quickly reverts.", "good", actor)
            local lvl = core.spell_level(actor, "xedra_dreamer_generate_accelerated_time")
            core.schedule(math.floor((lvl + 1) * 750), "xedra:dreams_inventors.generate_accelerated_time_continue", { actor = actor })
            local gain = (core.spell_exp_for_level("xedra_dreamer_generate_accelerated_time", lvl + 1)
                - core.spell_exp_for_level("xedra_dreamer_generate_accelerated_time", lvl))
                / formulas.spell_train_factor(actor, 200)
            core.adjust_spell_exp(actor, "xedra_dreamer_generate_accelerated_time", gain, "+=")
            return true
        end
        core.remove_effect(actor, "effect_xedra_dreamer_generate_accelerated_time")
        core.msg("The world regains color as it speeds up.", "neutral", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.generate_accelerated_time_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_xedra_dreamer_generate_accelerated_time") then
            core.msg("<color_light_gray>Grey</color> fields of time start seeping from your body.", "good", actor)
            core.add_effect(actor, "effect_xedra_dreamer_generate_accelerated_time", -1)
            local lvl = core.spell_level(actor, "xedra_dreamer_generate_accelerated_time")
            core.schedule(math.floor((lvl + 1) * 750), "xedra:dreams_inventors.generate_accelerated_time_continue", { actor = actor })
            return true
        end
        core.remove_effect(actor, "effect_xedra_dreamer_generate_accelerated_time")
        core.msg("The world regains color as it speeds up.", "neutral", actor)
        return false
    end,
})

