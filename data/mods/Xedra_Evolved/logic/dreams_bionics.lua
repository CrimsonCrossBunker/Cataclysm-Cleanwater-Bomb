local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local core = require("logic.shared.core")
local services = ccb.services

local BANNED_WAR_ACTIVITIES_MENTAL = {
    ACT_READ = true, ACT_EBOOKSAVE = true, ACT_TIDY_UP = true, ACT_MOP = true,
    ACT_VEHICLE_DECONSTRUCTION = true, ACT_MULTIPLE_DIS = true, ACT_MULTIPLE_FISH = true,
    ACT_FISH = true, ACT_GENERIC_GAME = true, ACT_GAME = true, ACT_DISASSEMBLE = true,
    ACT_SOCIALIZE = true, ACT_VIBE = true, ACT_MULTIPLE_FARM = true,
}

local BANNED_WAR_ACTIVITIES_PHYSICAL = {
    ACT_LOCKPICK = true, ACT_REPAIR_ITEM = true, ACT_MEND_ITEM = true, ACT_VEHICLE_REPAIR = true,
    ACT_RELOAD = true, ACT_FIRSTAID = true, ACT_MILK = true, ACT_HACKSAW = true,
    ACT_BOLTCUTTING = true, ACT_HAIRCUT = true, ACT_SHAVE = true, ACT_CRACKING = true,
}

local CBM_REPLACEMENTS = {
    { "bio_inventor_mana_kj_penalty_switch", "bio_power_weakness" },
    { "bio_inventor_calorie_storage", "bio_drain" },
    { "bio_inventor_creative_fuel", "bio_dis_shock" },
    { "bio_inventor_book_burn_boost", "bio_leaky" },
}
hooks.define({
    id = "xedra:dreams_inventors.inventor_cbm_degradation_breakdown",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        for _, pair in ipairs(CBM_REPLACEMENTS) do
            if core.has_bionic(actor, pair[1]) then
                core.lose_bionic(actor, pair[1])
                core.add_bionic(actor, pair[2])
            end
        end
        core.msg("You hear a sudden crack!", "neutral", actor)
        if core.is_avatar(actor) then
            core.msg("Your lack of an inventor's aura is breaking the bionics that depend on it!", "neutral", actor)
        else
            core.msg("My bionics are falling apart!  It isn't me!", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.inventor_cbm_degradation",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "INVENTOR") then
            return false
        end
        for _, pair in ipairs(CBM_REPLACEMENTS) do
            if core.has_bionic(actor, pair[1]) then
                return true
            end
        end
        return false
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "INVENTOR") then
            return false
        end
        for _, pair in ipairs(CBM_REPLACEMENTS) do
            if core.has_bionic(actor, pair[1]) then
                hooks.call("xedra:dreams_inventors.inventor_cbm_degradation_breakdown", { actor = actor })
                return true
            end
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.rust_inventor_items",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local item = (type(p) == "table" and p.item) or core.resolve_target(p)
        core.set_char_hp(item, "ALL", 2, "-=")
        core.msg("You hear a sudden crack!", "neutral", actor)
        core.msg("Your lack of an inventor's aura makes items created by their fevered mind rapidly degrade!", "neutral", actor)
        core.msg("My items are falling apart!  It isn't me!", "neutral", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.inventor_crafted_degradation",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return not core.has_trait_bool(core.resolve_actor(p), "INVENTOR")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "INVENTOR") then
            return false
        end
        core.run_inv_items(actor, "all", nil, { { flags = { "INVENTOR_CRAFTED" } } }, function(item)
            hooks.call("xedra:dreams_inventors.rust_inventor_items", { actor = actor, item = item })
        end)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.inventor_crafted_gear",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_trait_bool(core.resolve_actor(p), "INVENTOR")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "INVENTOR") then
            return false
        end
        core.run_inv_items(actor, "all", nil, { { flags = { "INVENTOR_CRAFTED" } } }, function(item)
            hooks.call("xedra:dreams_inventors.gear_inventor_items", { actor = actor, item = item })
        end)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.inventor_sleep_gaming",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_item(actor, "inventor_gaming_rig_on") then
            return false
        end
        local bonus = math.floor((3 * core.skill(actor, "deduction")) + 3)
        core.set_global("morale_game_inventor", bonus)
        core.add_morale(actor, "morale_game_inventor", bonus, bonus, 1800, 900)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.lucid_dream_force_end",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.remove_effect(core.resolve_actor(p), "effect_lucid_dream")
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.lucid_dream_force_start",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.add_effect(actor, "effect_lucid_dream", (core.spell_level(actor, "dreamer_lucid_dreams") + 1) * 700)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.lucid_dream_start",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_lucid_dream" then
            return false
        end
        local pos = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        if pos then
            core.set_var(actor, "lucid_dream_teleport", pos)
        end
        local snap = core.char_snap(actor) or {}
        local needs = snap.needs or {}
        core.set_var(actor, "hp_before_lucid", core.char_hp(actor, "ALL", false) / 6)
        core.set_var(actor, "pain_before_lucid", (snap.creature and snap.creature.pain) or 0)
        core.set_var(actor, "kcal_before_lucid", needs.stored_kcal or 0)
        core.set_var(actor, "thirst_before_lucid", needs.thirst or 0)
        core.set_var(actor, "blood_before_lucid", core.vitamin(actor, "blood"))
        core.set_var(actor, "redcells_before_lucid", core.vitamin(actor, "redcells"))
        core.set_var(actor, "rad_before_lucid", core.char_val_extra(actor, "rad"))
        core.grant_trait(actor, "LUCID_DREAM")
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.lucid_dream_end",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_lucid_dream" then
            return false
        end
        core.notice("You wake up.", actor)
        services.activities.offer_interruption(core.expand_text(services.translate("You wake up."), actor))
        core.teleport_actor(actor, core.var_tripoint(actor, "lucid_dream_teleport"))
        core.set_char_hp(actor, "ALL", core.var_num(actor, "hp_before_lucid"), "=")
        core.set_pain(actor, core.var_num(actor, "pain_before_lucid"), "=")
        core.adjust_calories(actor, core.var_num(actor, "kcal_before_lucid"), "=", true)
        core.set_char_val_extra(actor, "thirst", core.var_num(actor, "thirst_before_lucid"), "=")
        core.adjust_vitamin(actor, "blood", core.var_num(actor, "blood_before_lucid"), "=")
        core.adjust_vitamin(actor, "redcells", core.var_num(actor, "redcells_before_lucid"), "=")
        core.set_char_val_extra(actor, "rad", core.var_num(actor, "rad_before_lucid"), "=")
        core.remove_effect(actor, "bleed")
        core.lose_trait(actor, "LUCID_DREAM")
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.lucid_rebirth",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_lucid_dream")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_lucid_dream") then
            return { prevent_death = false }
        end
        core.adjust_vitamin(actor, "blood", core.var_num(actor, "blood_before_lucid"), "=")
        if actor then
            services.characters.prevent_death(actor)
        end
        core.set_char_hp(actor, "ALL", 1, "=")
        hooks.call("xedra:dreams_inventors.lucid_dream_force_end", { actor = actor })
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.offworld_acquisitions_assets",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_MAIN")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.offworld_acquisitions_raw_materials",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_MAIN")
        end
        return true
    end,
})

-- Standalone fallback for evil_eye holy symbol (wrapped via bombastic_perks when active).
hooks.define({
    id = "xedra:dreams_inventors.absit_invidia_holy_symbol",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return core.has_trait_bool(actor, "perk_absit_invidia")
            and type(p) == "table" and p.effect == "effect_evil_eye"
            and core.worn_has_flag(actor, "ANTI_EVIL_EYE_GEAR")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "perk_absit_invidia")
            and type(p) == "table" and p.effect == "effect_evil_eye"
            and core.worn_has_flag(actor, "ANTI_EVIL_EYE_GEAR")
        then
            core.remove_effect(actor, "effect_evil_eye")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.solar_spirit_aoe_flare",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.resolve_actor(p) ~= nil
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if not core.has_species(actor, "PLANT")
            and not core.has_effect(actor, "blind")
            and not core.has_flag(actor, "GLARE_RESIST")
            and not core.worn_has_flag(actor, "SUN_GLASSES")
        then
            core.add_effect(actor, "blind", core.rand_int(5, 12))
        end
        if core.has_flag(actor, "SUNDEATH") or core.has_flag(actor, "SUNBURN_SUPERNATURAL") then
            core.cast_spell(actor, "solar_spirit_flare_spell_sundeath_hit_monster", false, { hit_self = true })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.stare1_5",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if core.has_effect(actor, "effect_telepathic_psi_armor") or core.has_flag(actor, "TEEPSHIELD") then
            core.msg("You sense <npc_name> trying to enter your mind, but you repel it!", "warning", actor, target)
            return true
        end
        transition.call_eoc("EOC_STARE2", { actor = actor, target = target })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.stare1",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if core.worn_has_flag(actor, "MAGICAL_MIND_PROTECTION") then
            core.msg("You sense <npc_name> trying to enter your mind, but your magic protects you!", "warning", actor, target)
            return true
        end
        hooks.call("xedra:dreams_inventors.stare1_5", { actor = actor, target = target })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.stare",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if core.worn_has_flag(actor, "DIMENSIONAL_ANCHOR") or core.has_flag(target, "DIMENSIONAL_ANCHOR") then
            core.msg("You feel a strange reverberation across your body.", "warning", actor)
            return true
        end
        hooks.call("xedra:dreams_inventors.stare1", { actor = actor, target = target })
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.summon_dream_drainer_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?", loc = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        local loc = type(p) == "table" and p.loc or nil
        core.creature_cast_spell(target, "dream_drainer_maker_real", { target = loc, min_level = 1 })
        core.remove_item(actor, "dream_drainer_catalyst")
        core.abandon_mission(actor, "MISSION_KILL_DREAM_DRAINER")
        core.assign_mission(actor, "MISSION_KILL_DREAM_DRAINER")
        core.msg("The mosquito consumes the catalyst and suddenly starts filling with air as it reshapes itself.", "mixed", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.summon_dream_drainer",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        local loc = core.find_location(actor)
        hooks.call("xedra:dreams_inventors.summon_dream_drainer_2", {
            actor = actor,
            target = target,
            loc = loc,
        })
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.war_form_banned_activity_mental",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local act = type(p) == "table" and p.activity or nil
        if core.has_trait_bool(actor, "WEREWOLF_HYBRID_FORM_TRAITS") and act and BANNED_WAR_ACTIVITIES_MENTAL[act] then
            if actor then
                services.activities.cancel(actor)
            end
            core.msg("Your mind is filled with the urge to sink your fangs into your enemies' throats, leaving no room for these passive activities.", "bad", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.war_form_banned_activity_physical",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local act = type(p) == "table" and p.activity or nil
        if core.has_trait_bool(actor, "WEREWOLF_HYBRID_FORM_TRAITS") and act and BANNED_WAR_ACTIVITIES_PHYSICAL[act] then
            if actor then
                services.activities.cancel(actor)
            end
            core.msg("Your war form lacks the fine dexterity for that.", "bad", actor)
            return true
        end
        return false
    end,
})
