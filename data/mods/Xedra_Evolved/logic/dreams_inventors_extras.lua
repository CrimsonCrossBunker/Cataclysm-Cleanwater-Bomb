local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local services = ccb.services

local DREAMER_SPELL_POOL = {
    "banish_nether_monsters", "banish_dark_monsters", "dream_blade", "dream_dagger",
    "dream_armor", "banish_nether_monsters", "banish_dark_monsters", "spell_summon_twin",
    "spell_dreamer_clairvoyance", "spell_dreamer_clairvoyance_eff", "summon_shifter",
    "summon_sapient_light", "make_constructed_hammer", "summon_duplicator",
    "teleport_coin", "summon_ophanim", "summon_winch", "dreamer_lucid_dreams",
    "spell_ethereal_wings", "spell_karma_arms", "spell_stalker_eyes", "spell_devil_tail",
    "xedra_dreamer_time_bubble", "xedra_dreamer_generate_accelerated_time",
}

local EATER_SPELL_POOL = {
    "spring_heeled_leap", "blood_boil", "self_healing", "supercoffee", "spell_rage",
    "spell_stamina_wonder", "spell_night_vision", "spell_dodge", "spell_endurance",
    "spell_invisibility", "spell_clairvoyance", "spell_melee_damage", "spell_spear",
    "spell_speed_wonder", "spell_weak", "spell_unbreakable", "point_blank",
    "xedra_eater_stabilize_reality", "xedra_eater_erosion",
}

hooks.define({
    id = "xedra:dreams_inventors.xe_debug_output",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local keys = {
            "magic_potential", "allow_sequence", "eater_dreamer_sequence",
            "inventor_dreamsmith_sequence", "xe_eater_leveling", "xe_dreamer_leveling",
        }
        for _, key in ipairs(keys) do
            core.msg(key .. ": <global_val:" .. key .. ">", "info", actor)
        end
        return true
    end,
})

local GIVE_SPELL_SPECS = {
    { id = "xedra:dreams_inventors.xe_give_spell_1", key = "xe_spell_1", min_ded = nil, index = 1 },
    { id = "xedra:dreams_inventors.xe_give_spell_2", key = "xe_spell_2", min_ded = 3, index = 2 },
    { id = "xedra:dreams_inventors.xe_give_spell_3", key = "xe_spell_3", min_ded = 6, index = 3 },
    { id = "xedra:dreams_inventors.xe_give_spell_4", key = "xe_spell_4", min_ded = 8, index = 4 },
}

for _, spec in ipairs(GIVE_SPELL_SPECS) do
    local p_schema = {
        actor = "creature?",
        xe_spell_1 = "string?",
        xe_spell_2 = "string?",
        xe_spell_3 = "string?",
        xe_spell_4 = "string?",
    }
    hooks.define({
        id = spec.id .. ".can",
        kind = "query",
        params = p_schema,
        run = function(p)
            if not spec.min_ded then
                return true
            end
            return core.skill(core.resolve_actor(p), "deduction") >= spec.min_ded
        end,
    })
    hooks.define({
        id = spec.id,
        kind = "action",
        params = p_schema,
        when = spec.min_ded and function(p)
            return core.skill(core.resolve_actor(p), "deduction") >= spec.min_ded
        end or nil,
        run = function(p)
            local actor = core.resolve_actor(p)
            if spec.min_ded and core.skill(actor, "deduction") < spec.min_ded then
                return false
            end
            local spell_id = type(p) == "table" and p[spec.key] or ""
            local sg = core.safe_id("spell", spell_id)
            if actor and sg then
                services.spells.set_level(actor, sg, math.floor(core.spell_level(actor, spell_id) + 1))
            end
            return true
        end,
    })
end

hooks.define({
    id = "xedra:dreams_inventors.xe_give_spell_selector",
    kind = "action",
    params = {
        actor = "creature?",
        xe_spell_1 = "string?",
        xe_spell_2 = "string?",
        xe_spell_3 = "string?",
        xe_spell_4 = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        local choices = {}
        for _, spec in ipairs(GIVE_SPELL_SPECS) do
            choices[#choices + 1] = {
                index = spec.index,
                query_id = spec.id .. ".can",
                action_id = spec.id,
                label = "<spell_name:<context_val:" .. spec.key .. ">>",
                description = "<spell_description:<context_val:" .. spec.key .. ">>",
                hotkey = tostring(spec.index),
                show_disabled = true,
            }
        end
        core.run_choice_menu("Choose your Destiny", choices, actor, nil, {
            xe_spell_1 = type(p) == "table" and p.xe_spell_1 or "",
            xe_spell_2 = type(p) == "table" and p.xe_spell_2 or "",
            xe_spell_3 = type(p) == "table" and p.xe_spell_3 or "",
            xe_spell_4 = type(p) == "table" and p.xe_spell_4 or "",
        }, { allow_cancel = false })
        return true
    end,
})

local function pick_four_spells(pool)
    return {
        xe_spell_1 = pool[services.random.native_int(1, #pool)],
        xe_spell_2 = pool[services.random.native_int(1, #pool)],
        xe_spell_3 = pool[services.random.native_int(1, #pool)],
        xe_spell_4 = pool[services.random.native_int(1, #pool)],
    }
end

hooks.define({
    id = "xedra:dreams_inventors.pick_spell_dreamer",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local picks = pick_four_spells(DREAMER_SPELL_POOL)
        picks.actor = actor
        core.set_global("xe_dreamer_leveling", core.global_num("xe_dreamer_leveling") - 1)
        hooks.call("xedra:dreams_inventors.xe_give_spell_selector", picks)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.pick_spell_eater",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local picks = pick_four_spells(EATER_SPELL_POOL)
        picks.actor = actor
        core.set_global("xe_eater_leveling", core.global_num("xe_eater_leveling") - 1)
        hooks.call("xedra:dreams_inventors.xe_give_spell_selector", picks)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.xe_queue_leveling",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not hooks.query("xedra:dreams_inventors.banned_dream_magic_traits", { actor = actor }) then
            return false
        end
        for _ = 1, math.floor(core.global_num("xe_eater_leveling")) do
            hooks.call("xedra:dreams_inventors.pick_spell_eater", { actor = actor })
        end
        for _ = 1, math.floor(core.global_num("xe_dreamer_leveling")) do
            hooks.call("xedra:dreams_inventors.pick_spell_dreamer", { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.xe_magic_bad_dreams",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("eater_dreamer_sequence") < -1 and core.global_num("inventor_dreamsmith_sequence") < -1 then
            return core.deact_char(actor, "eoc_deact:EOC_XE_MAGIC_BAD_DREAMS")
        end
        if core.has_effect(actor, "sleep")
            and (core.global_num("eater_dreamer_sequence") > 0 or core.global_num("inventor_dreamsmith_sequence") > 0)
        then
            services.messages.add(services.snippets.native_random("XE_BAD_DREAMS") or "", "bad")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_fail",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.msg("The buddy needs books to burn!", "bad", core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_start",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local item = (type(p) == "table" and p.item) or core.resolve_target(p)
        core.set_var(actor, "amount_of_burned_books", core.var_num(actor, "amount_of_burned_books") + 1)
        core.kill_creature(item)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.adjust_vitamin(core.resolve_actor(p), "burned_books", 1, "-=")
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_gain",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.var_num(core.resolve_actor(p), "amount_of_burned_books") > 0
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        local amt = core.var_num(actor, "amount_of_burned_books")
        if amt > 0 then
            core.adjust_vitamin(actor, "burned_books", amt, "+=")
            core.msg("Your mind fills with information as the books burn!", "good", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_activated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.set_var(actor, "amount_of_burned_books", 0)
        core.run_inv_items(actor, "manual_mult", nil, {
            { category = "manuals" },
            { category = "ma_manuals" },
            { category = "books" },
        }, function(item)
            hooks.call("xedra:dreams_inventors.bio_inventor_book_burn_boost_start", { actor = actor, item = item })
        end, function()
            hooks.call("xedra:dreams_inventors.bio_inventor_book_burn_boost_fail", { actor = actor })
        end)
        hooks.call("xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_gain", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_calorie_storage_activated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.add_effect(core.resolve_actor(p), "effect_bio_inventor_calorie_storage", -1)
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.bio_inventor_calorie_storage_deactivated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.adjust_vitamin(actor, "stored_calories", 0, "=")
        core.remove_effect(actor, "effect_bio_inventor_calorie_storage")
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.calorie_storage_convert",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_bio_inventor_calorie_storage")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_bio_inventor_calorie_storage") then
            return false
        end
        local snap = core.char_snap(actor) or {}
        local stored_kcal = (snap.needs and snap.needs.stored_kcal) or 0
        local calories_needed = core.var_num(actor, "calories_needed")
        local reserve = core.vitamin(actor, "stored_calories")
        if stored_kcal <= calories_needed then
            if reserve >= 100 then
                core.adjust_calories(actor, 100, "+=", true)
                core.adjust_vitamin(actor, "stored_calories", 100, "-=")
            elseif reserve > 0 then
                core.adjust_calories(actor, reserve, "+=", true)
                core.adjust_vitamin(actor, "stored_calories", reserve, "-=")
                core.msg("The last of your orbiting calories settle inside your body.", "mixed", actor)
            end
        elseif stored_kcal >= (calories_needed * 1.05) then
            core.adjust_calories(actor, 100, "-=", true)
            core.adjust_vitamin(actor, "stored_calories", 75, "+=")
        end
        return true
    end,
})

local CALORIE_SIZE_CHAIN = {
    { id = "xedra:dreams_inventors.calorie_storage_check_size_huge", flag = "HUGE", mult = 2, next_hook = "xedra:dreams_inventors.calorie_storage_convert" },
    { id = "xedra:dreams_inventors.calorie_storage_check_size_large", flag = "LARGE", mult = 1.5, next_hook = "xedra:dreams_inventors.calorie_storage_check_size_huge" },
    { id = "xedra:dreams_inventors.calorie_storage_check_size_small", flag = "SMALL", mult = 1 / 3, next_hook = "xedra:dreams_inventors.calorie_storage_check_size_large" },
    { id = "xedra:dreams_inventors.calorie_storage_check_size_tiny", flag = "TINY", mult = 1 / 8, next_hook = "xedra:dreams_inventors.calorie_storage_check_size_small" },
}

for _, step in ipairs(CALORIE_SIZE_CHAIN) do
    hooks.define({
        id = step.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_flag(actor, step.flag) then
                core.set_var(actor, "calories_needed", core.var_num(actor, "calories_needed") * step.mult)
                hooks.call("xedra:dreams_inventors.calorie_storage_convert", { actor = actor })
                return true
            end
            hooks.call(step.next_hook, { actor = actor })
            return false
        end,
    })
end

hooks.define({
    id = "xedra:dreams_inventors.calorie_storage",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_bio_inventor_calorie_storage") then
            return core.deact_char(actor, "eoc_deact:EOC_calorie_storage")
        end
        core.set_var(actor, "calories_needed", 95000)
        hooks.call("xedra:dreams_inventors.calorie_storage_check_size_tiny", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.caster_necklace_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.is_wearing(actor, "dream_attuning_necklace") then
            return false
        end
        for _, school in ipairs({ "DREAMER", "EATER", "DREAMSMITH", "INVENTOR" }) do
            core.set_spell_adj(actor, "level", school, "", "", 5, "+=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.inventor_creative_fuel",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.vitamin(actor, "creative_spark") > 0 then
            core.adjust_vitamin(actor, "creative_spark", 1, "-=")
            core.set_bionic_power(actor, services.random.native_float(900000000, 1100000000), "+=")
            core.msg("Some of your brillance is converted into electricity.", "info", actor)
            return true
        end
        core.msg("Your creativity isn't potent enough to be converted to electricity.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:dreams_inventors.increase_berserker",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_items(core.resolve_actor(p), "dreamforged_knuckle_berserk", 1, 0)
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_items(actor, "dreamforged_knuckle_berserk", 1, 0) then
            core.msg("BERSERK +1.", "debug", actor)
            core.set_global("BERSERKER", core.global_num("BERSERKER") + 1)
            return true
        end
        return false
    end,
})
