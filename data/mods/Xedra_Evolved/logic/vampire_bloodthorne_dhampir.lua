local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local services = ccb.services

local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local wg = require("logic.shared.weather_glamour")

local BODY_PARTS = { "head", "torso", "arm_l", "arm_r", "leg_l", "leg_r" }
local HEAL_PARTS = { "arm_r", "arm_l", "leg_r", "leg_l", "torso", "head" }

local RANGED_SKILLS = { "pistol", "rifle", "shotgun", "smg", "launcher", "gun" }

local BANDAGE_CASES = {
    { idx = 1, score = 0, item = "bloodthorne_druid_bandage_01" },
    { idx = 2, score = 20, item = "bloodthorne_druid_bandage_02" },
    { idx = 3, score = 40, item = "bloodthorne_druid_bandage_03" },
}

local PURGE_VAMPIRISM_CORE_TRAITS = {
    "VAMPIRE", "VAMPIRE_TRUCE", "VAMPIRE_BLOOD_ARTS", "EYEGLEAM", "BLOOD_FUN",
    "VAMPIRIC_STRENGTH", "VAMPIRE_HEALTH_BONUS", "VAMPIRE_HEIGHTENED_SENSES",
    "VAMPIRE_SILENT_MOVE", "STAMINAFORBLOOD", "COMMUNE_NIGHT", "COAGULANTWEAVE",
    "VAMPIRE_SENSE_CHILDR", "VAMPIRE2", "BLOODHEAL", "VAMPIRIC_DODGE",
    "VAMPIRE_STEALTH_BON", "VAMPIRE_FEAR_GAZE", "VAMPIRE_FEIGN_DEATH",
    "VAMPIRE_WALK_ON_WALL", "VAMPIRE_BEAST_CLAWS", "VAMPIRE_BEAST_CLAWS_",
    "VAMPIRE_SEE_HEAT", "VAMPIRE_BLOOD_TEMPOR", "VAMPIRE3",
}

local PURGE_VAMPIRISM_WEAKNESS_TRAITS = {
    "VAMPIRE_WEAKNESS_MORE_BLOOD", "VAMPIRE_WEAKNESS_GROTESQUE",
    "VAMPIRE_WEAKNESS_EARTH_SLEEP", "VAMPIRE_WEAKNESS_HOLY_BURN",
    "VAMPIRE_WEAKNESS_VAST_WATER_BURN", "VAMPIRE_WEAKNESS_ANIMAL_HATE",
    "VAMPIRE_WEAKNESS_FIRE_VULNERABLE", "VAMPIRE_WEAKNESS_COLD_BLOODED",
    "VAMPIRE_WEAKNESS_NEED_LIVING_BLOOD", "VAMPIRE_WEAKNESS_NEED_HUMAN_BLOOD",
    "VAMPIRE_WEAKNESS_BLOOD_CRAVING", "VAMPIRE_WEAKNESS_NO_FUN",
}

local DHAMPIR_TIER1_POWERS = {
    "EYEGLEAM", "STAMINAFORBLOOD", "COMMUNE_NIGHT", "VAMPIRIC_STRENGTH",
    "VAMPIRIC_RESILIENCE", "VAMPIRE_HEIGHTENED_SENSES", "VAMPIRE_SILENT_MOVE",
    "VAMPIRE_HEALTH_BONUS", "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT",
    "DHAMPIR_REDUCED_COLD_TEMPS",
}

local DHAMPIR_WEAKNESSES_SOBER = {
    "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "DHAMPIR_WEAKNESS_SUN_SLEEPINESS",
    "DHAMPIR_WEAKNESS_SLOW_HEALING", "DHAMPIR_WEAKNESS_ANIMAL_DISCORD",
    "DHAMPIR_WEAKNESS_WATER_PAIN", "DHAMPIR_WEAKNESS_CORPSELIKE_PALLOR",
}

local DHAMPIR_WEAKNESSES_BLOODED = {
    "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "DHAMPIR_WEAKNESS_SUN_SLEEPINESS",
    "DHAMPIR_WEAKNESS_SLOW_HEALING", "DHAMPIR_WEAKNESS_ANIMAL_DISCORD",
    "DHAMPIR_WEAKNESS_WATER_PAIN", "DHAMPIR_WEAKNESS_CORPSELIKE_PALLOR",
    "DHAMPIR_WEAKNESS_BLOODTHIRST", "DHAMPIR_WEAKNESS_OVERWHELMING_ARROGANCE",
    "DHAMPIR_WEAKNESS_SLOWER_BLOOD_GAIN", "DHAMPIR_WEAKNESS_LOWER_KCAL_FROM_FOOD",
    "DHAMPIR_WEAKNESS_BURNED_BY_THE_SUN",
}

local function wielded_is_ranged(actor)
    for _, sk in ipairs(RANGED_SKILLS) do
        if core.wielded_has_skill(actor, sk) then
            return true
        end
    end
    return false
end

local function is_vampiric_creature(target)
    if not target then
        return false
    end
    return core.has_species(target, "VAMPIRE")
        or core.has_species(target, "VAMPIRE_ANATHEMA")
        or core.has_trait_bool(target, "VAMPIRE")
end

local function heartvine_drain_delay(actor)
    return math.floor(
        3600
            - (formulas.vampire_total_tier_one_traits(actor) * 15)
            - (formulas.vampire_total_tier_two_traits(actor) * 45)
            - (formulas.vampire_total_tier_three_traits(actor) * 135)
    )
end

local function check_arvore_query(hook_id, old_eoc_id, actor)
    if type(hooks.provider_info) == "function" and hooks.provider_info(hook_id) ~= nil then
        return hooks.query(hook_id, { actor = actor }) == true
    end
    return transition.test_eoc(old_eoc_id, { actor = actor }) == true
end

local function grant_random_missing_trait(actor, trait_ids)
    if not actor then
        return false
    end
    local gids = {}
    for _, tid in ipairs(trait_ids) do
        local gid = core.safe_id("mutation", tid)
        if gid then
            gids[#gids + 1] = gid
        end
    end
    if #gids == 0 then
        return false
    end
    local r = services.progression.grant_random_missing(actor, "mutation", gids)
    return r.ok and r.value and r.value.granted ~= nil
end

local function resolve_zombie_bite_resistance(actor)
    if services.random.native_probability(1, 4) then
        core.remove_effect(actor, "zombie_virus")
        core.remove_effect(actor, "effect_xe_ddotd_zombie_virus_resistance")
        core.msg("You've started feeling a bit better.  Maybe your unique condition has saved you from the zombie bite's inexorable death…this time.", "good", actor)
    else
        core.schedule(86400, "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection_followup", { actor = actor })
    end
end

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_create_thorn_prison",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = type(p) == "table" and p.target or nil
        core.transform_pos_radius(core.creature_pos(actor), 2, "ter_arvore_summoned_brambles")
        if core.char_snap(actor) ~= nil then
            for _, bp in ipairs(BODY_PARTS) do
                core.add_effect(actor, "bleed", 300, bp, 5)
            end
        else
            core.add_effect(actor, "bleed", 300, nil, 10)
        end
        if is_vampiric_creature(actor) then
            local dur = 10 + (core.sum_traits_cat(caster, "ARVORE_ALCHEMY", "ALL") / 3)
            core.add_effect(actor, "effect_bloodthorne_druid_thorn_prison", dur)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_heal_from_spilled_blood_count",
    kind = "action",
    params = { actor = "creature?", bloody_terrain = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.set_var(actor, "blood_total_healing", core.var_num(actor, "blood_total_healing") + 2)
        local pt = type(p) == "table" and p.bloody_terrain or nil
        if pt then
            core.transform_pos_radius(pt, 0, "ter_bloodthorne_druid_heal_from_spilled_blood")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_heal_from_spilled_blood",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local snap = core.char_snap(actor)
        local origin = (snap and snap.creature and snap.creature.position) or core.creature_pos(actor)
        if origin then
            local rad = math.floor(
                2 + (0.2 * formulas.bloodthorn_druid_traits_sum(actor))
                    + (0.05 * core.sum_traits_cat(actor, "ARVORE_ALCHEMY", "ALL"))
            )
            local pg = services.world.points_nearby(origin, { max_radius = rad })
            for _, pt_entry in ipairs((pg and pg.items) or {}) do
                local pt = pt_entry.position
                if pt and core.pos_in_field(pt, "fd_blood")
                    and (core.pos_terrain_has_flag(pt, "PLOWABLE")
                        or core.pos_terrain_has_flag(pt, "SHRUB")
                        or core.pos_terrain_has_flag(pt, "YOUNG"))
                then
                    hooks.call("xedra:vampire.bloodthorne_druid_heal_from_spilled_blood_count", {
                        actor = actor,
                        bloody_terrain = pt,
                    })
                end
            end
        end
        core.msg("There are <u_val:blood_total_healing> points worth of healing in nearby blood.", "debug", actor)
        if core.var_num(actor, "blood_total_healing") > 0 then
            wg.distribute_spilled_blood_healing(actor, HEAL_PARTS)
            core.msg("You draw on spilled blood and your wounds are healed.", "good", actor)
        else
            core.msg("You finish the spell but there is no spilled blood for you to draw on.", "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_protect_from_vampirism",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) == "table" and p.effect == "vampire_virus"
            and core.has_effect(actor, "effect_bloodthorne_druid_prevent_vampirism")
        then
            core.remove_effect(actor, "effect_bloodthorne_druid_prevent_vampirism")
            core.msg("As you feel the burning in your veins, your sapshield creaks to life.", "good", actor)
            local dur = 300 + (20 * formulas.bloodthorn_druid_traits_sum(actor))
                + (5 * core.sum_traits_cat(actor, "ARVORE_ALCHEMY", "ALL"))
            core.add_effect(actor, "effect_bloodthorne_druid_prevent_vampirism_active", dur)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_purge_vampirism",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (core.has_effect(actor, "vampire_virus") and core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT")) then
            return false
        end
        local natural = check_arvore_query("xedra:paraclesians.check_arvore_on_natural_terrain", "EOC_CONDITION_CHECK_ARVORE_ON_NATURAL_TERRAIN", actor)
            or check_arvore_query("xedra:paraclesians.check_arvore_in_the_forest", "EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST", actor)
        if natural then
            core.notice("You dream of chalices of flowing blood and endless night, of the moon filling half the sky, of red eyes in the dark, when your dream is interrupted with the sensation of dozens of thorns pricking you from the inside.  You wake with a start, in terrible pain…but free of your curse.", actor)
            if actor then
                services.characters.adjust(actor, { pain = math.floor(30 + services.random.native_int(0, 30)) })
            end
            core.remove_effect(actor, "vampire_virus")
            for _, tid in ipairs(PURGE_VAMPIRISM_CORE_TRAITS) do
                core.lose_trait(actor, tid)
            end
            core.adjust_vitamin(actor, "human_blood_vitamin", 0, "=")
            core.add_morale(actor, "morale_nightmare", services.random.native_int(-30, -15), -30, 3600, 1800)
        else
            core.msg("You have terrible dreams of blood and darkness, interrupted by the sensation of prickling thorns.  You need to sleep out in the wild places if you want your curse to be purged.", "mixed", actor)
            if actor then
                services.characters.adjust(actor, { pain = math.floor(10 + services.random.native_int(0, 10)) })
            end
            core.add_morale(actor, "morale_nightmare", services.random.native_int(-30, -15), -30, 3600, 1800)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.open_dialogue_vampire_hunter_bloodthorne_perform_cure",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "TALK_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_purge_vampirism_in_other",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.add_effect(actor, "narcosis", 1800)
        core.add_effect(actor, "sleep", 1800)
        core.assign_activity(actor, "ACT_GENERIC_EOC", 1800)
        core.schedule(1800, "xedra:vampire.open_dialogue_vampire_hunter_bloodthorne_perform_cure", { actor = actor })
        if core.has_trait_bool(actor, "VAMPIRE") then
            core.notice("You wait as the heartvines do their work.  Once they're done they retract, leaving you with deep lacerations and terrible pain…but without your curse.", actor)
        else
            core.notice("You wait as the heartvines do their work.  Once they're done they retract, leaving you in terrible pain…but without your curse.", actor)
        end
        local max_dmg = formulas.vampire_bloodthorne_maximal_cure_damage(actor)
        for _, bp in ipairs(BODY_PARTS) do
            core.set_char_hp(actor, bp, services.random.native_float(max_dmg / 2, max_dmg), "-=")
        end
        if actor then
            services.characters.adjust(actor, { pain = math.floor(30 + services.random.native_int(0, 30)) })
        end
        core.remove_effect(actor, "vampire_virus")
        for _, tid in ipairs(PURGE_VAMPIRISM_CORE_TRAITS) do
            core.lose_trait(actor, tid)
        end
        for _, tid in ipairs(PURGE_VAMPIRISM_WEAKNESS_TRAITS) do
            core.lose_trait(actor, tid)
        end
        core.remove_effect(actor, "vampire_need_living_blood")
        core.remove_morale(actor, "morale_vw_no_fun")
        core.adjust_vitamin(actor, "human_blood_vitamin", 0, "=")
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_regain_blood",
    kind = "action",
    params = { actor = "creature?", target = "creature?", blood_bonus = "number?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = type(p) == "table" and p.target or nil
        local bonus = ((type(p) == "table" and tonumber(p.blood_bonus)) or 0)
            + (50 * formulas.bloodthorn_druid_traits_sum(target))
            + (25 * core.sum_traits_cat(target, "ARVORE_ALCHEMY", "ALL"))
        core.adjust_vitamin(actor, "blood", bonus, "+=")
        core.adjust_vitamin(actor, "redcells", bonus, "+=")
        return true
    end,
})

for _, spec in ipairs(BANDAGE_CASES) do
    local activate_id = string.format("xedra:vampire.bloodthorne_druid_stop_bleeding_case_%d_activate", spec.idx)
    hooks.define({
        id = activate_id,
        kind = "action",
        params = { actor = "creature?", item = "item?" },
        run = function(p)
            core.activate_item_action(type(p) == "table" and p.item or nil, core.resolve_actor(p), "heal")
            return true
        end,
    })
    hooks.define({
        id = string.format("xedra:vampire.bloodthorne_druid_stop_bleeding_case_%d", spec.idx),
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            core.run_inv_items(actor, "random", nil, { { id = spec.item } }, function(item)
                hooks.call(activate_id, { actor = actor, item = item })
            end)
            return true
        end,
    })
end

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_stop_bleeding_cleanup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        for _, spec in ipairs(BANDAGE_CASES) do
            core.remove_item(actor, spec.item)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_stop_bleeding",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local score = (2 * formulas.bloodthorn_druid_traits_sum(actor))
            + core.sum_traits_cat(actor, "ARVORE_ALCHEMY", "ALL")
        for _, spec in ipairs(BANDAGE_CASES) do
            if score == spec.score then
                core.spawn_item(actor, spec.item, 1)
                hooks.call(string.format("xedra:vampire.bloodthorne_druid_stop_bleeding_case_%d", spec.idx), { actor = actor })
                core.schedule(1, "xedra:vampire.bloodthorne_druid_stop_bleeding_cleanup", { actor = actor })
                break
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_bloodthorn_druid_upgrade_ready") then
            core.add_effect(actor, "formication", 600, "RANDOM")
            core.add_effect(actor, "formication", 600, "RANDOM")
            core.schedule(core.rand_int(300, 36000), "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_periodic_blood_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (core.has_effect(actor, "vampire_virus") and core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT")) then
            return false
        end
        if not core.has_effect(actor, "sleep") then
            core.msg("You feel a burning sensation in your veins and your heartvines writhe.", "mixed", actor)
            core.add_effect(actor, "bleed", -1, "RANDOM", 1)
            core.add_effect(actor, "formication", 600, "RANDOM")
            core.add_effect(actor, "formication", 600, "RANDOM")
        else
            if core.has_trait_bool(actor, "VAMPIRE3") and services.random.native_probability(1, 4) then
                core.msg("Your heartvines thrash in your sleep.", "mixed", actor)
                core.add_effect(actor, "bleed", -1, "RANDOM", 1)
            end
            if core.has_trait_bool(actor, "VAMPIRE2") and not core.has_trait_bool(actor, "VAMPIRE3")
                and services.random.native_probability(1, 8)
            then
                core.msg("Your heartvines twitch in your sleep.", "mixed", actor)
                core.add_effect(actor, "bleed", -1, "RANDOM", 1)
            end
            if core.has_effect(actor, "vampire_virus")
                and not core.has_trait_bool(actor, "VAMPIRE2")
                and not core.has_trait_bool(actor, "VAMPIRE3")
                and services.random.native_probability(1, 16)
            then
                core.msg("Your heartvines stir in your sleep.", "mixed", actor)
                core.add_effect(actor, "bleed", -1, "RANDOM", 1)
            end
        end
        if core.vitamin(actor, "human_blood_vitamin") >= 1 then
            core.adjust_vitamin(actor, "human_blood_vitamin", 10, "-=")
        end
        core.adjust_vitamin(actor, "blood", 100, "-=")
        core.adjust_vitamin(actor, "redcells", 50, "-=")
        core.schedule(heartvine_drain_delay(actor), "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_periodic_blood_drain", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_upgrade_gain_heartwhip",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = type(p) == "table" and p.target or nil
        if core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT")
            and not core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP")
            and target and core.has_species(target, "VAMPIRE")
            and not wielded_is_ranged(actor)
        then
            core.add_effect(actor, "effect_bloodthorn_druid_upgrade_ready", 604800)
            core.schedule(core.rand_int(300, 36000), "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication", { actor = actor })
            core.learn_recipe(actor, "xe_bloodthorn_druid_upgrade_recipe")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_upgrade_gain_progression",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = type(p) == "table" and p.target or nil
        if not (core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP")
            and not wielded_is_ranged(actor)
            and is_vampiric_creature(target))
        then
            return false
        end
        local snap = core.char_snap(actor)
        local has_weapon = snap and snap.creature and snap.creature.has_weapon == true
        local delta = ((not has_weapon) or (core.wielded_has_flag(actor, "MAGIC_FOCUS") and core.wielded_has_flag(actor, "REACH3")))
            and 1 or 0.3334
        local kills = core.var_num(actor, "bloodthorn_druid_vampire_heartwhip_kills") + delta
        core.set_var(actor, "bloodthorn_druid_vampire_heartwhip_kills", kills)
        if kills >= core.var_num(actor, "bloodthorn_druid_vampires_killed_to_upgrade")
            and not core.has_effect(actor, "effect_bloodthorn_druid_upgrade_ready")
            and not core.has_trait_bool(actor, "BLOODTHORNE_DRUID_CREATE_THORN_PRISON")
        then
            if core.sum_traits_cat(actor, "ARVORE_ALCHEMY", "ALL") >= core.var_num(actor, "bloodthorn_druid_required_arvore_traits") then
                core.add_effect(actor, "effect_bloodthorn_druid_upgrade_ready", 604800)
                core.schedule(core.rand_int(300, 36000), "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication", { actor = actor })
            else
                core.msg("Your heartvines twitch as the vampire dies, but soon grow quiescent.  They need more elemental power in order to catalyze the vampire blood into new thornwitchery.", "mixed", actor)
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_warning",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) == "table" and p.effect == "vampire_virus"
            and core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT")
        then
            core.msg("You feel a burning sensation in your veins and your heartvines twitch.  The blood-drinkers have infected you with their foul curse.  Rest within the wilds to allow your heartvines to purge it, before they destroy you in their attempt.", "mixed", actor)
            core.schedule(heartvine_drain_delay(actor), "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_periodic_blood_drain", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_bleed_stolen_blood",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "DHAMPIR_TRAIT") or core.vitamin(actor, "human_blood_vitamin") <= -1000 then
            return false
        end
        local bleeding = false
        for _, bp in ipairs(BODY_PARTS) do
            if core.effect_intensity(actor, "bleed", bp) >= 1 then
                bleeding = true
                break
            end
        end
        if not bleeding then
            return false
        end
        for _, bp in ipairs(BODY_PARTS) do
            local inten = core.effect_intensity(actor, "bleed", bp)
            if inten >= 1 then
                core.msg("Bleed intensity for bodypart is <context_val:bleed_intensity>.", "debug", actor, nil, { bleed_intensity = inten })
                core.adjust_vitamin(actor, "human_blood_vitamin", inten / 2, "-=")
            end
        end
        core.schedule(10, "xedra:vampire.dhampir_bleed_stolen_blood", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_new_power_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.msg("You have unlocked a new ability from your use of your tainted blood.", "mixed", core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_new_power_reset_value",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.set_var(core.resolve_actor(p), "dhampir_blood_spent_compare_value_for_powers", 0)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_new_weakness_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.msg("Your use of your vampiric powers has caused you to gain a new frailty.", "bad", core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_new_power",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "DHAMPIR_TRAIT") then
            return core.deact_char(actor, "eoc_deact:EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS")
        end
        local score = formulas.vampire_total_tier_one_traits(actor)
            + services.random.native_int(0, 5)
            + services.random.native_int(0, 5)
        if score >= 11 then
            if type(hooks.provider_info) == "function"
                and hooks.provider_info("xedra:vampire.dhampir_gain_new_power_tier_2") ~= nil
            then
                hooks.call("xedra:vampire.dhampir_gain_new_power_tier_2", { actor = actor })
            else
                transition.call_eoc("EOC_DHAMPIR_GAIN_NEW_POWER_TIER_2", { actor = actor }, { optional = true })
            end
        elseif grant_random_missing_trait(actor, DHAMPIR_TIER1_POWERS) then
            hooks.call("xedra:vampire.dhampir_gain_new_power_message", { actor = actor })
            hooks.call("xedra:vampire.dhampir_gain_new_power_reset_value", { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_check_for_power_upgrades",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "DHAMPIR_TRAIT") then
            return core.deact_char(actor, "eoc_deact:EOC_DHAMPIR_CHECK_FOR_POWER_UPGRADES")
        end
        local spent = core.var_num(actor, "dhampir_blood_spent_compare_value_for_powers")
        if spent <= 0 then
            return false
        end
        local target_value = 100000
            + (formulas.vampire_total_tier_one_traits(actor) * 5000)
            + (formulas.vampire_total_tier_two_traits(actor) * 7500)
            + (formulas.vampire_total_tier_three_traits(actor) * 10000)
        core.msg("Odds of gaining a new power are <u_val:dhampir_blood_spent_compare_value_for_powers> in <context_val:target_value>.", "debug", actor, nil, {
            target_value = target_value,
        })
        if (not core.has_effect(actor, "sleep")) and services.random.native_probability(spent, target_value) then
            hooks.call("xedra:vampire.dhampir_gain_new_power", { actor = actor })
        else
            core.set_var(actor, "dhampir_blood_spent_compare_value_for_powers", spent - (services.random.native_int(0, 2) + 1))
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_weaknesses",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "dhampir_have_ever_drunk_blood") == 0 then
            if grant_random_missing_trait(actor, DHAMPIR_WEAKNESSES_SOBER) then
                hooks.call("xedra:vampire.dhampir_gain_new_weakness_message", { actor = actor })
            end
            return true
        end
        if grant_random_missing_trait(actor, DHAMPIR_WEAKNESSES_BLOODED) then
            hooks.call("xedra:vampire.dhampir_gain_new_weakness_message", { actor = actor })
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_weaknesses_tier_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "dhampir_have_tier_2_weakness") ~= 1 then
            hooks.call("xedra:vampire.dhampir_gain_weaknesses", { actor = actor })
            core.set_var(actor, "dhampir_have_tier_2_weakness", 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_gain_weaknesses_tier_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "dhampir_have_tier_3_weakness") ~= 1 then
            hooks.call("xedra:vampire.dhampir_gain_weaknesses", { actor = actor })
            core.set_var(actor, "dhampir_have_tier_3_weakness", 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_update_blood_spent_amounts",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "DHAMPIR_TRAIT") then
            return core.deact_char(actor, "eoc_deact:EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS")
        end
        local cur = core.vitamin(actor, "human_blood_vitamin")
        core.set_var(actor, "dhampir_currently_blood_vitamin_level", cur)
        local prev = core.var_num(actor, "dhampir_previous_blood_vitamin_level")
        if cur < (prev - 1) then
            local spent = prev - cur
            core.msg("This round's blood spent was <context_val:temp_value>", "debug", actor, nil, { temp_value = spent })
            core.set_var(
                actor,
                "dhampir_blood_spent_compare_value_for_powers",
                core.var_num(actor, "dhampir_blood_spent_compare_value_for_powers") + spent
            )
        end
        core.set_var(actor, "dhampir_previous_blood_vitamin_level", cur)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.dhampir_weakness_bloodlust_checks",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "DHAMPIR_WEAKNESS_BLOODTHIRST") then
            return core.deact_char(actor, "eoc_deact:EOC_DHAMPIR_WEAKNESS_BLOODLUST_CHECKS")
        end
        core.add_morale(actor, "morale_craving_human_blood", -30, -90, 21600, 10800)
        core.add_effect(actor, "effect_dhampir_bloodlust_cravings", services.random.native_float(10800, 21600))
        core.msg("Crimson clouds your vision as you are overcome with an urge to drink blood.", "bad", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "zombie_virus") and core.has_effect(actor, "effect_xe_ddotd_zombie_virus_resistance") then
            resolve_zombie_bite_resistance(actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) == "table" and p.effect == "zombie_virus"
            and core.has_any_trait(actor, { "VAMPIRE", "DHAMPIR_TRAIT" })
            and not core.has_trait_bool(actor, "VAMPIRE4")
        then
            core.add_effect(actor, "effect_xe_ddotd_zombie_virus_resistance", 176400)
            resolve_zombie_bite_resistance(actor)
            return true
        end
        return false
    end,
})
