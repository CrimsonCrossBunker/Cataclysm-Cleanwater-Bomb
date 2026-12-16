local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local wg = require("logic.shared.weather_glamour")

local BODY_PARTS = { "head", "arm_l", "arm_r", "torso", "leg_r", "leg_l" }
local HEAL_PARTS = { "torso", "head", "arm_l", "arm_r", "leg_l", "leg_r" }

local FANTASY_RUACH_SPECIES = { "LIZARDFOLK", "GOBLIN", "GOBLIN_FORGE", "ORC", "OGRE", "RAVENFOLK", "DWARF", "ELF", "FEY" }
local HUMANOID_RUACH_SPECIES = { "CHANGELING", "HOMULLUS", "FERAL", "HUMAN", "RENFIELD" }
local PARACLESIAN_OR_VAMP_SPECIES = { "IERDE", "ARVORE", "UNDINE", "SYLPH", "SALAMANDER", "VAMPIRE" }
local ANIMAL_NON_ZOMBIE_SPECIES = { "MAMMAL", "AMPHIBIAN", "BIRD", "REPTILE", "FISH" }
local INSECT_RUACH_SPECIES = { "INSECT", "CENTIPEDE", "INSECT_FLYING", "SPIDER" }
local MESMERIZE_WEAK_SPECIES = { "FERAL", "RENFIELD", "CYBORG" }
local PLAGUE_FATAL_EFFECTS = { "common_cold", "influenza", "tetanus", "rat_bite_fever", "infected", "asthma" }
local LILIT_SHELTER_FURN = { "f_large_groundsheet", "f_fema_groundsheet", "f_center_groundsheet", "f_groundsheet" }
local LILIT_SHELTER_TER = { t_improvised_shelter_filled = true, t_improvised_shelter = true, t_arvore_living_tent = true }
local LILIN_DEATH_CLEAR_EFFECTS = {
    "corroding", "dazed", "downed", "stunned", "venom_blind", "sap",
    "staggered_character", "nausea", "bleed", "blind", "deaf", "grabbed", "tpollen",
}
local LILIN_ATTR_CHOICES = {
    { index = 1, query_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_strength.can", action_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_strength", label = "Empower your Strength", description = "Gain strength bonuses when using From Strength to Strength.", show_disabled = true },
    { index = 2, query_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_dexterity.can", action_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_dexterity", label = "Empower your Dexterity", description = "Gain dexterity and dodge bonuses when using From Strength to Strength.", show_disabled = true },
    { index = 3, query_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_perception.can", action_id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_perception", label = "Empower your Perception", description = "Gain perception bonuses when using From Strength to Strength.", show_disabled = true },
}
local LILIN_ATTR_GRANTS = {
    { key = "dexterity", trait = "LILIN_ATTRIBUTE_BONUSES_DEXTERITY" },
    { key = "perception", trait = "LILIN_ATTRIBUTE_BONUSES_PERCEPTION" },
    { key = "strength", trait = "LILIN_ATTRIBUTE_BONUSES_STRENGTH" },
}
local RUACH_CAP_CHECK_ORDER = {
    { trait = "LILIN_HOLD_MORE_RUACH", cap = 3360 },
    { trait = "LILIN_HOLD_MORE_RUACH_2", cap = 5040 },
    { trait = "LILIN_HOLD_MORE_RUACH_3", cap = 6720 },
}
local SUSTENANCE_TIERS = {
    humanoid = { hidden_hunger = true, kcal = { 200, 300 }, thirst = { 10, 25 }, vit = { 15, 30 } },
    plant = { hidden_hunger = true, kcal = { 0, 250 }, thirst = { 0, 15 }, vit = { 0, 10 } },
    nether = { hidden_hunger = false, kcal = { -500, 500 }, thirst = { -25, 25 }, vit = { -30, 30 } },
    paraclesian = { hidden_hunger = false, kcal = { 65, 125 }, thirst = { 2, 6 }, vit = { 1, 8 } },
    animal = { hidden_hunger = false, kcal = { 20, 40 }, thirst = { 1, 3 }, vit = { 1, 4 } },
}

local function is_character(c) return core.char_snap(c) ~= nil end
local function is_monster(c) local cs = core.creature_snap(c); return cs ~= nil and cs.kind == "monster" end
local function is_outside(c) local snap = core.char_snap(c); return snap ~= nil and snap.creature ~= nil and snap.creature.outside == true end

local function has_any_species(c, list)
    if not c then return false end
    for _, sp in ipairs(list) do
        if core.has_species(c, sp) then return true end
    end
    return false
end

local function is_dinomod_ruach(c) return c ~= nil and core.has_species(c, "DINOSAUR") and not core.has_species(c, "ZOMBIE") end
local function is_fantasy_ruach(c) return has_any_species(c, FANTASY_RUACH_SPECIES) end
local function is_humanoid_ruach_target(c) return c ~= nil and not core.has_species(c, "ZOMBIE") and (has_any_species(c, HUMANOID_RUACH_SPECIES) or is_fantasy_ruach(c)) end
local function is_animal_ruach_target(c)
    if not c then return false end
    if core.has_species(c, "CYBORG") or core.has_species(c, "KRAKEN") or is_dinomod_ruach(c) then return true end
    return (not core.has_species(c, "ZOMBIE")) and has_any_species(c, ANIMAL_NON_ZOMBIE_SPECIES)
end

local function disease_duration(caster, base_lo, base_hi)
    local mult = ((core.has_trait(caster, "INFIMMUNE") * 0.25) + 1)
        * ((core.has_trait(caster, "DISIMMUNE") * 0.25) + 1)
        * ((core.has_trait(caster, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)
    local ruach = core.vitamin(caster, "lilin_ruach_vitamin")
    return core.rand_int(1 + (ruach * base_lo * mult), 15 + (ruach * base_hi * mult))
end

local function apply_ruach_drain_limb_damage(actor)
    local dmg = math.max((core.effect_intensity(actor, "effect_lilin_ruach_drain_side_effects") / 2) - 3, 0)
    for _, bp in ipairs(BODY_PARTS) do core.damage_creature(actor, "biological", dmg, bp) end
end

local function apply_ruach_side_effects(actor, caster, is_dialogue)
    local next_int = core.effect_intensity(actor, "effect_lilin_ruach_drain_side_effects") + 1
    core.add_effect(actor, "effect_lilin_ruach_drain_side_effects", 259200, nil, next_int)
    local now_int = core.effect_intensity(actor, "effect_lilin_ruach_drain_side_effects")
    if is_dialogue then
        if caster and core.has_effect(actor, "effect_lilin_allowed_ruach_drain") then
            if now_int >= 1 then core.npc_mood_write(caster, "fear", 1 + (now_int / 2), "+=") end
            if services.random.native_int(0, 1) == 1 and now_int >= 1 then core.npc_mood_write(caster, "trust", 1 + (now_int / 2), "-=") end
            if services.random.native_int(0, 2) == 2 and now_int >= 2 then core.npc_mood_write(caster, "value", 1 + (now_int / 2), "-=") end
        end
    elseif is_character(actor) and now_int >= 2 then
        if caster then
            if services.random.native_int(0, 2) == 2 and now_int >= 1 then core.npc_mood_write(caster, "fear", 1, "+=") end
            if services.random.native_int(0, 2) == 2 and now_int >= 3 then core.npc_mood_write(caster, "trust", 1, "-=") end
            if services.random.native_int(0, 2) == 2 and now_int >= 5 then core.npc_mood_write(caster, "value", 1, "-=") end
        end
    elseif is_monster(actor) then
        if now_int >= 2 then
            core.set_char_val_extra(actor, "morale", 5 + (now_int * 3), "-=")
            core.damage_creature(actor, "biological", math.max((now_int * 1.5) - 3, 0), nil)
        end
        if now_int >= 4 then core.add_effect(actor, "staggered", math.max((now_int - 3) * 2, 0), nil, 1) end
        return
    else
        return
    end
    apply_ruach_drain_limb_damage(actor)
    if services.random.native_int(0, 1) == 1 and now_int >= 2 then core.set_char_val_extra(actor, "sleepiness", 2 + (now_int * 1.5), "+=") end
    if now_int >= 4 then core.add_effect(actor, "staggered_character", math.max((now_int - 3) * 2, 0), nil, 1) end
    if is_dialogue then core.add_effect(actor, "effect_lilin_allowed_ruach_drain", 259200) end
end

local function apply_sustenance_tier(caster, tier)
    if tier.hidden_hunger then core.add_effect(caster, "effect_xe_hidden_hunger", core.rand_int(5400, 10800)) end
    local snap = core.char_snap(caster)
    local needs = snap and snap.needs or {}
    if (needs.stored_kcal or 0) <= 118000 then
        core.adjust_calories(caster, services.random.native_float(tier.kcal[1], tier.kcal[2]), "+=", core.global_num("true") ~= 0)
    end
    if (needs.thirst or 0) >= -60 then
        core.set_char_val_extra(caster, "thirst", services.random.native_float(tier.thirst[1], tier.thirst[2]), "-=")
    end
    for _, vit in ipairs({ "iron", "vitC", "calcium" }) do
        core.adjust_vitamin(caster, vit, services.random.native_float(tier.vit[1], tier.vit[2]), "+=")
    end
end

local function max_ruach_cap(actor)
    return 1680 + (core.has_trait(actor, "LILIN_HOLD_MORE_RUACH") * 1680)
        + (core.has_trait(actor, "LILIN_HOLD_MORE_RUACH_2") * 3360)
        + (core.has_trait(actor, "LILIN_HOLD_MORE_RUACH_3") * 5040)
end

local function update_max_ruach(actor)
    if core.vitamin(actor, "lilin_ruach_vitamin") < max_ruach_cap(actor) then return false end
    local cap = 1680
    for i = 3, 1, -1 do
        local entry = RUACH_CAP_CHECK_ORDER[i]
        if core.has_trait_bool(actor, entry.trait) then cap = entry.cap; break end
    end
    core.adjust_vitamin(actor, "lilin_ruach_vitamin", cap, "=")
    return true
end

local function run_plague_proximity(actor)
    if core.chars_nearby(actor, 30, "any") <= 0 then return false end
    local r = services.npcs.loaded()
    for _ = 1, 2 do
        for _, n in ipairs((r and r.ok and r.value) or {}) do
            hooks.call("xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_npc", { actor = n.handle or n, target = actor })
        end
    end
    return true
end

local function handle_disease_melee_strike(p)
    local actor, victim = core.resolve_actor(p), type(p) == "table" and p.target or nil
    local snap = core.char_snap(actor)
    local has_weapon = snap and snap.creature and snap.creature.has_weapon == true
    local hits, ruach = (type(p) == "table" and tonumber(p.hits)) or 0, core.vitamin(actor, "lilin_ruach_vitamin")
    if victim and core.has_trait_bool(actor, "LILIN_DISEASE_MELEE_STRIKES") and services.random.native_probability(math.max(ruach / 1000, 1), 10) and not has_weapon and hits ~= 0 then
        core.add_effect(victim, "effect_lilin_supernatural_disease", core.rand_int(1 + (ruach * 0.09), 15 + (ruach * 0.24)))
        return true
    end
    return false
end

local function handle_mesmerism_removal(p)
    local actor = core.resolve_actor(p)
    if core.has_effect(actor, "stunned") and core.has_effect(actor, "effect_lilin_mesmerize_tracker") then
        core.remove_effect(actor, "effect_lilin_mesmerize_tracker"); core.remove_effect(actor, "stunned"); return true
    end
    return false
end

local function in_lilit_vulnerable_shelter(actor)
    if services.gameplay.environment.dimension() ~= "default" or is_outside(actor) then return false end
    if actor and services.characters.is_in_vehicle(actor).value == true then return false end
    for _, f in ipairs(LILIT_SHELTER_FURN) do
        if core.char_on_furniture(actor, f) then return false end
    end
    return not LILIT_SHELTER_TER[core.char_terrain_id(actor)]
end

local function apply_mesmerize_effects(actor)
    local dur = core.var_num(actor, "lilin_mesmerize_duration")
    core.add_effect(actor, "stunned", dur)
    core.add_effect(actor, "effect_lilin_mesmerize_tracker", dur)
    core.msg("You beguile <u_name> and they stand in a daze.", "good", actor)
end

local function set_drain_spell_disabled(actor)
    local gid = core.safe_id("spell", "lilin_drain_ruach_short_ranged_spell")
    if actor and gid then services.spells.set_level(actor, gid, -1) end
end

local function gain_humanoid_ruach(actor, caster)
    local amt = services.random.native_float(200, 300)
    if core.has_trait_bool(caster, "LILIN_GAIN_EXTRA_RUACH_FROM_SLEEPY_PEOPLE") and core.has_effect(actor, "asleep") then
        amt = amt * 1.5
    end
    core.adjust_vitamin(caster, "lilin_ruach_vitamin", amt, "+=")
end

local RUACH_DRAIN_TIERS = {
    { check = is_humanoid_ruach_target, lo = 200, hi = 300, msg = "You feel a rush of warmth as you absorb the ruach.", humanoid = true },
    { check = function(a) return has_any_species(a, { "PLANT", "MIGO" }) end, lo = 1, hi = 400, msg = "You feel a rush of warmth as you absorb the ruach, though your skin breaks out in goosebumps afterward." },
    { check = function(a) return core.has_species(a, "NETHER") end, lo = -800, hi = 800, nether = true },
    { check = function(a) return has_any_species(a, PARACLESIAN_OR_VAMP_SPECIES) end, lo = 20, hi = 60, msg = "You feel a moment of warmth as you absorb the ruach." },
    { check = is_animal_ruach_target, lo = 5, hi = 15, msg = "You feel a brief tingle as you absorb the animal's ruach.  Weak, but better than nothing." },
    { check = function(a) return has_any_species(a, INSECT_RUACH_SPECIES) end, lo = 2, hi = 7, msg = "You feel a slight prickling as you absorb the insect's ruach.  Barely worth bothering with." },
}

hooks.define({ id = "xedra:lilin_werewolf.conditions_lilin_dinomod_ruach_drain", kind = "query", params = { actor = "creature?" }, run = function(p) return is_dinomod_ruach(type(p) == "table" and p.actor or nil) end })
hooks.define({ id = "xedra:lilin_werewolf.conditions_lilin_fantasy_species_ruach_drain", kind = "query", params = { actor = "creature?" }, run = function(p) return is_fantasy_ruach(type(p) == "table" and p.actor or nil) end })

hooks.define({
    id = "xedra:lilin_werewolf.check_lilin_in_city_on_omt_enter", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "LILIN_TRAITS") then
            local pos = core.creature_pos(actor)
            core.set_var(actor, "lilit_is_in_civilization", (pos ~= nil and services.overmap.is_in_city(pos) == true) and 1 or 0); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.dreams_or_nightmares_vamps_and_lilin", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local is_vamp4 = core.has_trait_bool(core.resolve_actor(p), "VAMPIRE4")
        services.messages.add(services.snippets.native_random(is_vamp4 and "undead_wake_up" or "lilin_wake_up") or "", "neutral"); return is_vamp4
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_aoe_daze", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.cast_spell(actor, "lilin_aoe_daze_spell_real", false)
        local pos, msg = core.creature_pos(actor), core.expand_text(services.translate("You let out a piercing cry!"), actor)
        core.emit_sound_at(pos, 20, "alert", msg, false); core.emit_sound_at(pos, 35, "alert", msg, false)
        core.msg("You let out a piercing cry!", "neutral", actor); return true
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_aoe_line_disease", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = type(p) == "table" and p.actor or nil
        if not actor then return false end
        core.msg("You summon a wind filled with pestilence.", "neutral", actor)
        core.add_effect(actor, "effect_lilin_supernatural_disease", disease_duration(p.target, 0.09, 0.24)); return true
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_avoid_sleep", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.set_char_val_extra(actor, "sleepiness", services.random.native_float(200, 350), "-=")
        local snap = core.char_snap(actor)
        if ((snap and snap.needs and snap.needs.sleepiness) or 0) < 0 then core.set_char_val_extra(actor, "sleepiness", 0, "=") end
        core.set_char_val_extra(actor, "sleep_deprivation", 0, "=")
        core.msg("As a cool breeze touches your skin, you feel much more awake.", "good", actor); return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_blinding_target", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        local outside, in_civ = is_outside(actor), core.var_num(caster, "lilit_is_in_civilization")
        if (outside and in_civ == 0) or (not outside) then
            local ruach, t_mult = core.vitamin(caster, "lilin_ruach_vitamin"), core.has_trait(caster, "THRESH_LILIN") + 1
            core.add_effect(actor, "blind", services.random.native_float(((ruach * 8) * (ruach * 0.03)) * t_mult, ((ruach * 24) * (ruach * 0.075)) * t_mult))
            core.msg("<u_name>'s eyes film over with darkness.", "good", actor)
            return true
        end
        if outside and in_civ == 1 then core.msg("You cannot call up the darkness outdoors in a city.", "bad", actor) end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_change_weather_dense_fog_remove", kind = "action", params = { actor = "creature?" },
    run = function(p)
        if core.global_num("magic_weather_dense_fog") ~= 1 then return false end
        local actor = core.resolve_actor(p)
        core.msg("The thick fog begins to disperse.", "neutral", actor)
        wg.clear_dense_fog_weather(actor, nil, false)
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_change_weather_dense_fog", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("magic_weather_dense_fog") ~= 1 then
            core.msg("A thick fog begins to rise.", "neutral", actor)
            core.set_global("magic_weather_dense_fog", 1)
            core.add_effect(actor, "effect_controlling_weather_fog", 21600)
            core.schedule(core.rand_int(15, 45), "xedra:paraclesians.call_next_weather")
            local ruach, mp = core.vitamin(actor, "lilin_ruach_vitamin"), core.moon_phase()
            local moon_dist = (mp > 4) and (mp - 4) or ((mp - 4) * -1)
            core.schedule(core.rand_int((450 + (ruach / 10)) + (moon_dist * 360), (1800 + (ruach / 3)) + (moon_dist * 600)), "xedra:lilin_werewolf.lilin_change_weather_dense_fog_remove", { actor = actor })
            return true
        end
        wg.clear_dense_fog_weather(actor, "You release your command over the fog and it begins to disperse.", true)
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_disease_enhancement_damage", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        core.msg("You infuse your ruach into the plague-infected <u_name>.", "neutral", actor)
        core.add_effect(actor, "effect_lilin_supernatural_disease_focused", disease_duration(caster, 0.03, 0.09))
        local scale = math.max(core.vitamin(caster, "lilin_ruach_vitamin") / 3000, 1)
        if is_character(actor) then
            for _, bp in ipairs(BODY_PARTS) do core.damage_creature(actor, "biological", services.random.native_float(4, 8) * scale, bp) end
        else
            core.damage_creature(actor, "biological", services.random.native_float(10, 35) * scale, nil)
        end
        return true
    end,
})

for _, eid in ipairs({ "xedra:lilin_werewolf.lilin_disease_melee_strikes_character_attack", "xedra:lilin_werewolf.lilin_disease_melee_strikes_monster_attack" }) do
    hooks.define({ id = eid, kind = "action", params = { actor = "creature?", target = "creature?", hits = "number?" }, run = handle_disease_melee_strike })
end
hooks.define({
    id = "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance", kind = "action", params = { actor = "creature?", trait = "string?" },
    run = function(p) if type(p) == "table" and p.trait == "LILIN_DRAIN_RUACH_LONG_DISTANCE" then set_drain_spell_disabled(core.resolve_actor(p)); return true end; return false end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback_2", kind = "action", params = { actor = "creature?" },
    run = function(p) local actor = core.resolve_actor(p); if core.spell_level(actor, "lilin_drain_ruach_long_ranged_spell") >= 0 then set_drain_spell_disabled(actor); return true end; return false end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.spell_level(actor, "lilin_drain_ruach_long_ranged_spell") >= 0 or not core.has_trait_bool(actor, "LILIN_TRAITS") then
            return core.deact_char(actor, "eoc_deact:EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK")
        end
        hooks.call("xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback_2", { actor = actor })
        return true
    end,
})
for _, spec in ipairs(LILIN_ATTR_GRANTS) do
    local base = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_" .. spec.key
    hooks.define({ id = base .. ".can", kind = "query", params = { actor = "creature?" }, run = function() return true end })
    hooks.define({ id = base, kind = "action", params = { actor = "creature?" }, run = function(p) core.grant_trait(core.resolve_actor(p), spec.trait); return true end })
end
hooks.define({
    id = "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_initial", kind = "action", params = { actor = "creature?", trait = "string?" },
    run = function(p) if type(p) == "table" and p.trait == "LILIN_ATTRIBUTE_BONUSES" then core.run_choice_menu("Pick a choice", LILIN_ATTR_CHOICES, core.resolve_actor(p), nil, nil, { allow_cancel = false }); return true end; return false end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_gain_powers_at_night_active", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor, night = core.resolve_actor(p), services.gameplay.environment.is_night()
        if is_outside(actor) and night and services.random.native_probability(core.var_num(actor, "lilin_amount_of_ruach_spent_for_powers"), 250) and not core.has_effect(actor, "effect_gained_lilin_power") then
            if core.vitamin(actor, "lilin_ruach_vitamin") >= 1 then
                core.msg("Under the light of the moon, you realize a new way to use your stolen ruach to empower yourself.", "good", actor)
                core.adjust_vitamin(actor, "mutagen_lilin", 2500, "+=")
                core.adjust_vitamin(actor, "mutagen", 1000, "+=")
                if actor then services.mutations.mutate(actor, 0, true) end
                core.adjust_vitamin(actor, "mutagen_lilin", 2500, "-=")
                core.adjust_vitamin(actor, "mutagen", 1000, "-=")
                local delay = math.min(services.random.native_int(0, 86400) + (core.sum_traits_cat(actor, "LILIN", "ALL") * 1200), 604800)
                core.set_var(actor, "lilin_new_power_delay_timer", delay)
                core.add_effect(actor, "effect_gained_lilin_power", delay)
                core.set_var(actor, "lilin_amount_of_ruach_spent_for_powers", 0)
                core.set_var(actor, "lilin_amount_of_ruach_spent_for_powers_increaser", 1)
            end
            return true
        end
        if night then core.schedule(core.rand_int(3600, 7200), "xedra:lilin_werewolf.lilin_gain_powers_at_night_active", { actor = actor }) end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_gain_powers_at_night_setup", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_TRAITS") then return core.deact_char(actor, "eoc_deact:EOC_LILIN_GAIN_POWERS_AT_NIGHT_SETUP") end
        core.schedule(core.rand_int(3600, 7200), "xedra:lilin_werewolf.lilin_gain_powers_at_night_active", { actor = actor }); return true
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_incremental_speed_boost", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_INCREMENTAL_SPEED_BOOST") then return core.deact_char(actor, "eoc_deact:EOC_LILIN_INCREMENTAL_SPEED_BOOST") end
        core.add_effect(actor, "effect_lilin_incremental_speed_boost", -1, nil, core.effect_intensity(actor, "effect_lilin_incremental_speed_boost") + 1); return true
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_incremental_speed_boost_setup", kind = "action", params = { actor = "creature?", trait = "string?" },
    run = function(p)
        if type(p) == "table" and p.trait == "LILIN_INCREMENTAL_SPEED_BOOST" then
            core.schedule(math.floor(core.time_until_named("night_time", false)), "xedra:lilin_werewolf.lilin_incremental_speed_boost_trigger", { actor = core.resolve_actor(p) })
            return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_incremental_speed_boost_trigger", kind = "action", params = { actor = "creature?" },
    run = function(p) return hooks.call("xedra:lilin_werewolf.lilin_incremental_speed_boost", { actor = core.resolve_actor(p) }) == true end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_instant_heal", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local outside, night, moon, w = is_outside(actor), services.gameplay.environment.is_night(), core.moon_phase(), core.weather_id()
        local clear_sky = (w == "sunny" or w == "clear")
        if outside and night and moon ~= 0 and clear_sky then
            core.adjust_vitamin(actor, "lilin_ruach_vitamin", 1200 * formulas.lilin_has_ruach_efficiency(actor), "-=")
            core.msg("Your wounded flesh knits together in moments.", "neutral", actor)
            local heal = 25 * math.min(core.vitamin(actor, "lilin_ruach_vitamin") / 4000, 1)
            for _, bp in ipairs(HEAL_PARTS) do
                if core.char_hp(actor, bp, false) < core.char_hp(actor, bp, true) then core.set_char_hp(actor, bp, heal, "+=") end
            end
            return true
        end
        local err_msg = (moon == 0 and "You cannot heal yourself during the new moon!")
            or (((not outside) or (not night)) and "You must be outside in direct moonlight to heal yourself!")
            or ((not clear_sky) and "The moon is obscured by clouds and you cannot draw on its light to heal yourself!")
            or "[Debug] For some unknown reason you cannot heal yourself."
        core.msg(err_msg, "bad", actor)
        return false
    end,
})

for _, eid in ipairs({ "xedra:lilin_werewolf.lilin_mesmerism_removal_character", "xedra:lilin_werewolf.lilin_mesmerism_removal_monster" }) do
    hooks.define({ id = eid, kind = "action", params = { actor = "creature?" }, run = handle_mesmerism_removal })
end

hooks.define({
    id = "xedra:lilin_werewolf.lilin_mesmerize_target_2", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if is_character(actor) then
            if not core.worn_has_flag(actor, "WARDING_SYMBOL") then apply_mesmerize_effects(actor)
            else core.msg("Your target's protective charm means the beguilement fails to take effect!", "bad", actor) end
            return true
        end
        if has_any_species(actor, MESMERIZE_WEAK_SPECIES) then
            apply_mesmerize_effects(actor)
        elseif core.has_species(actor, "BIRD") then
            core.set_var(actor, "lilin_mesmerize_duration", core.var_num(actor, "lilin_mesmerize_duration") * 2)
            apply_mesmerize_effects(actor)
        elseif has_any_species(actor, PARACLESIAN_OR_VAMP_SPECIES) then
            core.set_var(actor, "lilin_mesmerize_duration", core.var_num(actor, "lilin_mesmerize_duration") * 0.75)
            apply_mesmerize_effects(actor)
        end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_mesmerize_target", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        local ruach, b3 = core.vitamin(caster, "lilin_ruach_vitamin"), core.has_trait(caster, "BEAUTIFUL3")
        local lo, hi = 48 + (ruach / 13) + (b3 * services.random.native_float(60, 180)), 96 + (ruach / 27) + (b3 * services.random.native_float(120, 360))
        core.set_var(actor, "lilin_mesmerize_duration", services.random.native_float(lo, hi))
        hooks.call("xedra:lilin_werewolf.lilin_mesmerize_target_2", { actor = actor, target = caster })
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_npc", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.msg("Running Lilit plague check on <u_name>.", "debug", actor)
        local health = core.char_health(actor)
        if health <= -185 and services.random.native_probability(1, 5) then
            for _, eff in ipairs(PLAGUE_FATAL_EFFECTS) do
                if core.has_effect(actor, eff) then core.kill_creature(actor); break end
            end
        end
        local no_disease = core.has_flag(actor, "NO_DISEASE") and 1 or 0
        local prog_num, prog_den = (1 + health) <= 0 and 1 or 0, 3 + (core.has_trait(actor, "DISRESISTANT") * 3) + (no_disease * 1000)
        for _, pair in ipairs({
            { pre = "pre_flu", eff = "influenza", msg = "Infecting <u_name> with the flu." },
            { pre = "pre_common_cold", eff = "common_cold", msg = "Infecting <u_name> with a cold." },
        }) do
            if core.has_effect(actor, pair.pre) and services.random.native_probability(prog_num, prog_den) then
                core.msg(pair.msg, "debug", actor)
                core.remove_effect(actor, pair.pre)
                core.add_effect(actor, pair.eff, core.rand_int(345600, 1036800))
            end
        end
        local has_any_resp = core.has_effect(actor, "pre_common_cold") or core.has_effect(actor, "common_cold")
            or core.has_effect(actor, "pre_flu") or core.has_effect(actor, "influenza")
        local init_num = 1 + (health <= 0 and 1 or 0) + (health <= -100 and 1 or 0) + (health <= -150 and 1 or 0) + (health <= -175 and 1 or 0)
        local init_den = 6 + (core.has_trait(actor, "DISRESISTANT") * 6) + (no_disease * 5000)
        if not has_any_resp and services.random.native_probability(init_num, init_den) then
            local is_cold = services.random.native_int(0, 1) == 1
            core.msg(is_cold and "Infecting <u_name> with pre-cold." or "Infecting <u_name> with pre-flu.", "debug", actor)
            core.add_effect(actor, is_cold and "pre_common_cold" or "pre_flu", core.rand_int(432000, 777600))
        end
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague", kind = "action", params = { actor = "creature?" },
    run = function(p) return run_plague_proximity(core.resolve_actor(p)) end,
})

for _, spec in ipairs({
    { id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_enhancement_damage", trait = "LILIN_DISEASE_ENHANCEMENT_DAMAGE", deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_ENHANCEMENT_DAMAGE" },
    { id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_melee_strikes", trait = "LILIN_DISEASE_MELEE_STRIKES", deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_MELEE_STRIKES" },
    { id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_stealth_modifier_in_darkness", trait = "LILIN_STEALTH_MODIFIER_IN_DARKNESS", deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_STEALTH_MODIFIER_IN_DARKNESS" },
}) do
    hooks.define({
        id = spec.id, kind = "action", params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not core.has_trait_bool(actor, spec.trait) then return core.deact_char(actor, spec.deact_key) end
            run_plague_proximity(actor); return true
        end,
    })
end

hooks.define({
    id = "xedra:lilin_werewolf.lilin_prevent_death_damage_tracker", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "LILIN_PREVENT_DEATH_TRIGGER") then
            for _, bp in ipairs(BODY_PARTS) do
                local hp = core.char_hp(actor, bp, false)
                if hp > 0 then core.set_var(actor, "lilin_return_from_death_hp_" .. bp, hp) end
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_prevent_death_processing", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_PREVENT_DEATH_TRIGGER") then return false end
        local eff_cost = 3000 * formulas.lilin_has_ruach_efficiency(actor)
        if core.vitamin(actor, "lilin_ruach_vitamin") > eff_cost then core.adjust_vitamin(actor, "lilin_ruach_vitamin", eff_cost, "-=")
        else core.adjust_vitamin(actor, "lilin_ruach_vitamin", 0, "=") end
        core.set_char_hp(actor, "ALL_MINOR", 999, "=")
        for _, bp in ipairs(BODY_PARTS) do core.set_char_hp(actor, bp, math.max(core.var_num(actor, "lilin_return_from_death_hp_" .. bp), 10), "=") end
        for _, vit in ipairs({ "redcells", "bad_food", "blood" }) do core.adjust_vitamin(actor, vit, 0, "=") end
        for _, eff in ipairs(LILIN_DEATH_CLEAR_EFFECTS) do core.remove_effect(actor, eff) end
        core.add_effect(actor, "lilit_prevent_death_escape", 15)
        core.add_effect(actor, "lilit_prevent_death_cooldown", 300)
        core.adjust_vitamin(actor, "lilin_ruach_vitamin", 360 * formulas.lilin_has_ruach_efficiency(actor), "+=")
        core.activate_trait(actor, "LILIN_TURN_INTO_OWL")
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_prevent_death_initiate", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_trait_bool(actor, "LILIN_PREVENT_DEATH_TRIGGER") and services.gameplay.environment.is_night()
            and not core.has_effect(actor, "onfire") and not core.char_in_field(actor, "fd_fire")
            and core.vitamin(actor, "lilin_ruach_vitamin") > 0 and not core.has_effect(actor, "lilit_prevent_death_cooldown")
        then
            services.characters.prevent_death(actor)
            core.notice("As yours wounds overtake you, you cast forth your spirit in the form of an owl.", actor)
            hooks.call("xedra:lilin_werewolf.lilin_prevent_death_processing", { actor = actor })
            return { prevent_death = true }
        end
        return { prevent_death = false }
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_side_effects", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p) apply_ruach_side_effects(core.resolve_actor(p), type(p) == "table" and p.target or nil, false); return true end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_side_effects_dialogue", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p) apply_ruach_side_effects(core.resolve_actor(p), type(p) == "table" and p.target or nil, true); return true end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_side_gain_sustenance", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if is_character(actor) then apply_sustenance_tier(caster, SUSTENANCE_TIERS.humanoid); return true end
        if is_humanoid_ruach_target(actor) then apply_sustenance_tier(caster, SUSTENANCE_TIERS.humanoid)
        elseif has_any_species(actor, { "PLANT", "MIGO" }) then apply_sustenance_tier(caster, SUSTENANCE_TIERS.plant)
        elseif core.has_species(actor, "NETHER") then apply_sustenance_tier(caster, SUSTENANCE_TIERS.nether)
        elseif has_any_species(actor, PARACLESIAN_OR_VAMP_SPECIES) then apply_sustenance_tier(caster, SUSTENANCE_TIERS.paraclesian)
        elseif is_animal_ruach_target(actor) then apply_sustenance_tier(caster, SUSTENANCE_TIERS.animal) end
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_dialogue", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        core.adjust_vitamin(caster, "lilin_ruach_vitamin", services.random.native_float(200, 300), "+=")
        core.msg("You feel a rush of warmth as you absorb the ruach.", "good", actor)
        core.set_var(actor, "lilin_ruach_drained_recently", 1)
        hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_effects_dialogue", { actor = actor, target = caster })
        if core.has_trait_bool(caster, "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") then
            hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_gain_sustenance", { actor = actor, target = caster })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_real", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if is_character(actor) then
            gain_humanoid_ruach(actor, caster)
            core.msg("You feel a rush of warmth as you absorb the ruach.", "good", actor)
            core.set_var(actor, "lilin_ruach_drained_recently", 1)
            hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_effects", { actor = actor, target = caster })
            if core.has_trait_bool(caster, "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") then
                hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_gain_sustenance", { actor = actor, target = caster })
            end
            return true
        end
        if core.has_trait_bool(caster, "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") then
            hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_gain_sustenance", { actor = actor, target = caster })
        end
        for _, tier in ipairs(RUACH_DRAIN_TIERS) do
            if tier.check(actor) then
                if tier.humanoid then
                    gain_humanoid_ruach(actor, caster); core.msg(tier.msg, "good", actor)
                elseif tier.nether then
                    local amt = services.random.native_float(tier.lo, tier.hi)
                    core.set_var(actor, "ruach_random_nether_amount", amt)
                    core.msg(amt > 0 and "You feel a moment of white heat as you absorb the ruach." or "You attempt to absorb the being's ruach but encounter only a yawning void that drains some of your own ruach back to it!", amt > 0 and "good" or "bad", actor)
                    core.adjust_vitamin(caster, "lilin_ruach_vitamin", amt, "+=")
                else
                    core.adjust_vitamin(caster, "lilin_ruach_vitamin", services.random.native_float(tier.lo, tier.hi), "+=")
                    core.msg(tier.msg, "good", actor)
                end
                hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_side_effects", { actor = actor, target = caster })
                return false
            end
        end
        core.msg("You try to absorb the <u_name>'s ruach but get only fragments.  Not enough to for a mouthful.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, caster = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if not core.has_trait_bool(caster, "TURN_INTO_OWL_TRAITS") and not core.has_trait_bool(caster, "LILIN_WAR_OWL_FORM_TRAITS") then
            hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_real", { actor = actor, target = caster })
            return true
        end
        core.msg("You cannot absorb ruach in this form.", "bad", actor)
        return false
    end,
})

hooks.define({ id = "xedra:lilin_werewolf.lilin_update_max_ruach_levels", kind = "action", params = { actor = "creature?" }, run = function(p) return update_max_ruach(core.resolve_actor(p)) end })

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_self_2", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "LILIN_TRAITS") and core.vitamin(actor, "lilin_ruach_vitamin") >= 1 then
            core.remove_effect(actor, "effect_lilin_no_ruach")
            core.adjust_vitamin(actor, "lilin_ruach_vitamin", 1, "-=")
            if core.vitamin(actor, "lilin_ruach_vitamin") == 0 then core.add_effect(actor, "effect_lilin_no_ruach", -1, nil, 1) end
            update_max_ruach(actor)
            return true
        end
        if core.vitamin(actor, "lilin_ruach_vitamin") == 0 and not core.has_effect(actor, "effect_lilin_no_ruach") and core.has_trait_bool(actor, "LILIN_TRAITS") then
            core.add_effect(actor, "effect_lilin_no_ruach", -1, nil, 1)
        end
        return false
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_drain_self", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_TRAITS") then return core.deact_char(actor, "eoc_deact:EOC_LILIN_RUACH_DRAIN_SELF") end
        hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_self_2", { actor = actor }); return true
    end,
})

hooks.define({
    id = "xedra:lilin_werewolf.lilin_ruach_ui_updater", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_TRAITS") then return core.deact_char(actor, "eoc_deact:EOC_LILIN_RUACH_UI_UPDATER") end
        local vit, cap = core.vitamin(actor, "lilin_ruach_vitamin"), 1680
        for _, entry in ipairs(RUACH_CAP_CHECK_ORDER) do
            if core.has_trait_bool(actor, entry.trait) then cap = entry.cap; break end
        end
        core.set_var(actor, "ruach_amount_for_graph", math.min(vit, cap))
        core.set_var(actor, "ruach_max_amount_for_graph", max_ruach_cap(actor))
        local days = vit / 240
        core.set_var(actor, "ruach_days_left", days >= 0 and math.floor(days) or math.ceil(days))
        update_max_ruach(actor)
        return true
    end,
})

for _, spec in ipairs({ { id = "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_off", fn = core.lose_trait }, { id = "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_on", fn = core.grant_trait } }) do
    hooks.define({
        id = spec.id, kind = "action", params = { actor = "creature?", effect = "string?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if type(p) == "table" and p.effect == "effect_lilin_speed_boost" and core.has_trait_bool(actor, "LILIN_UNCANNY_DODGE_WHILE_REAPING") then spec.fn(actor, "GENERIC_UNCANNY_DODGE_TRAIT"); return true end
            return false
        end,
    })
end
hooks.define({
    id = "xedra:lilin_werewolf.ruach_drained_awakening_penalties", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_lilin_ruach_drain_side_effects") then return false end
        local inten = core.effect_intensity(actor, "effect_lilin_ruach_drain_side_effects")
        core.set_char_val_extra(actor, "sleepiness", 40 + (inten * 20), "+=")
        core.add_effect(actor, "effect_lilin_health_effects_of_draining", 10 + (inten * services.random.native_float(10, 20)))
        if core.var_num(actor, "lilin_ruach_drained_recently") == 1 then core.set_var(actor, "lilin_ruach_drained_recently", 0); apply_ruach_drain_limb_damage(actor) end
        return true
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.sleeping_seized_by_lilit_effects", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.chars_nearby(actor, 45, "any") == 0 and core.has_effect(actor, "sleep") and services.gameplay.environment.is_night() and not core.has_effect(actor, "effect_sleep_shield") then
            core.add_effect(actor, "effect_lilin_ruach_drain_side_effects", 259200, nil, services.random.native_int(0, 2) + 1)
            services.messages.add(services.snippets.native_random("snippet_drained_by_lilit") or "", "bad")
            core.set_var(actor, "lilin_ruach_drained_recently", 1); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.sleeping_seized_by_lilit", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local chance_num = 1 + math.min(core.effect_intensity(actor, "effect_lilin_ruach_drain_side_effects") * 90, 180)
            + (core.effect_intensity(actor, "common_cold") > -1 and 15 or 0) + (core.effect_intensity(actor, "influenza") > -1 and 25 or 0)
            + (core.effect_intensity(actor, "pre_common_cold") > -1 and 7 or 0) + (core.effect_intensity(actor, "pre_flu") > -1 and 12 or 0)
        if not core.has_trait_bool(actor, "LILIN_TRAITS") and core.chars_nearby(actor, 45, "any") == 0 and services.gameplay.environment.is_night()
            and in_lilit_vulnerable_shelter(actor) and services.random.native_probability(chance_num, 365) and not core.worn_has_flag(actor, "WARDING_SYMBOL")
        then
            core.schedule(core.rand_int(10800, 18000), "xedra:lilin_werewolf.sleeping_seized_by_lilit_effects", { actor = actor }); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:lilin_werewolf.sleeping_seized_by_lilit_warning", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "LILIN_TRAITS") and core.chars_nearby(actor, 45, "any") == 0 and in_lilit_vulnerable_shelter(actor)
            and services.random.native_probability(1, 2) and (services.time.calendar().now.turns_since_cataclysm / 86400) <= 20
            and not core.has_effect(actor, "effect_lilin_attack_warning_cooldown")
        then
            core.notice("The night was a little rough.  You tossed and turned, aware of every single noise and creak of wood in a way you never were before all of this happened, before you finally fell asleep.  You weren't attacked and woke up without trouble, but you have to wonder if it's really safe, sleeping alone like this in an abandoned building?", actor)
            core.add_effect(actor, "effect_lilin_attack_warning_cooldown", 1728000); return true
        end
        return false
    end,
})
