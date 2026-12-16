local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")

local services = ccb.services

local PARACLESIAN_TRAITS = { "ARVORE", "HOMULLUS", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }

local GOSSAMER_RECIPES = {
    "tunic_gossamer", "sleeveless_tunic_gossamer", "doublet_gossamer", "dress_gossamer",
    "gown_gossamer", "cloak_gossamer", "jacket_light_gossamer", "robe_wizard_gossamer",
    "gloves_light_gossamer", "loincloth_gossamer", "pants_gossamer", "pants_no_pocket_gossamer",
    "skirt_gossamer", "skirt_long_gossamer", "socks_gossamer", "stockings_gossamer",
    "slippers_gossamer", "sheet_gossamer_patchwork", "gambeson_gossamer", "gambeson_hood_gossamer",
    "gambeson_pants_gossamer", "gambeson_batting_gossamer",
}

local DODGE_EFFECT_BY_SPELL_COUNT = {
    [0] = "effect_paraclesian_dodge_bonus_1",
    [15] = "effect_paraclesian_dodge_bonus_2",
    [25] = "effect_paraclesian_dodge_bonus_3",
}

local DRAG_INWARD_SPELLS = {
    [0] = "undine_drag_inward_spell_01",
    [4] = "undine_drag_inward_spell_02",
    [8] = "undine_drag_inward_spell_03",
    [12] = "undine_drag_inward_spell_04",
    [16] = "undine_drag_inward_spell_05",
    [20] = "undine_drag_inward_spell_06",
    [24] = "undine_drag_inward_spell_07",
}

local RAIN_STAGE_UP = {
    magic_weather_light_drizzle = "xedra:paraclesians.weather_control_light_drizzle_to_drizzle",
    magic_weather_drizzle = "xedra:paraclesians.weather_control_drizzle_to_rain",
    magic_weather_rain = "xedra:paraclesians.weather_control_rain_to_rainstorm",
    magic_weather_rainstorm = "xedra:paraclesians.weather_control_rainstorm_to_thunderstorm",
    magic_weather_thunder = "xedra:paraclesians.weather_control_thunderstorm_to_lightningstorm",
}

local RAIN_STAGE_DOWN = {
    magic_weather_light_drizzle = "xedra:paraclesians.weather_control_light_drizzle_to_nothing",
    magic_weather_drizzle = "xedra:paraclesians.weather_control_drizzle_to_light_drizzle",
    magic_weather_rain = "xedra:paraclesians.weather_control_rain_to_drizzle",
    magic_weather_rainstorm = "xedra:paraclesians.weather_control_rainstorm_to_rain",
    magic_weather_thunder = "xedra:paraclesians.weather_control_thunderstorm_to_rainstorm",
    magic_weather_lightning = "xedra:paraclesians.weather_control_lightningstorm_to_thunderstorm",
}

local SNOW_STAGE_UP = {
    magic_weather_flurries = "xedra:paraclesians.weather_control_flurries_to_snowing",
    magic_weather_snowing = "xedra:paraclesians.weather_control_snowing_to_snowstorm",
}

local SNOW_STAGE_DOWN = {
    magic_weather_flurries = "xedra:paraclesians.weather_control_flurries_to_nothing",
    magic_weather_snowing = "xedra:paraclesians.weather_control_snowing_to_flurries",
    magic_weather_snowstorm = "xedra:paraclesians.weather_control_snowstorm_to_snowing",
}

local FREEZING_TEMP_K = (((31 - 32) * 5) / 9) + 273.15

local function grant_random_missing_recipe(actor, recipe_ids)
    local resolved = {}
    for _, sid in ipairs(recipe_ids) do
        local gid = core.safe_id("recipe", sid)
        if gid then
            resolved[#resolved + 1] = gid
        end
    end
    if not actor or #resolved == 0 then
        return false
    end
    local r = services.progression.grant_random_missing(actor, "recipe", resolved)
    return r.ok and r.value and r.value.granted ~= nil
end

local function is_outside(actor)
    local cs = actor and core.creature_snap(actor) or nil
    return cs ~= nil and cs.outside == true
end

local function can_learn_gossamer(actor)
    return actor ~= nil
        and core.has_trait_bool(actor, "PARACLESIAN_LEARN_GOSSAMER_RECIPES")
        and not core.has_effect(actor, "effect_paraclesian_learned_gossamer")
end

local function schedule_weather_step(actor, hook_id, slow_fade)
    if not hook_id then
        return
    end
    local lo = core.var_num(actor, "weather_stage_up_lower_bound")
    local hi = core.var_num(actor, "weather_stage_up_upper_bound")
    if slow_fade and not core.has_effect(actor, "effect_controlling_weather") then
        lo = math.min(lo * services.random.native_float(2, 5), 1800)
        hi = math.min(hi * services.random.native_float(2, 5), 1800)
    end
    core.schedule(core.rand_int(lo, hi), hook_id, { actor = actor })
end

-- General Paraclesian and Arvore

hooks.define({
    id = "xedra:paraclesians.apply_paraclesian_dodge_bonus",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local sc = core.spell_count(actor, "ARVORE")
        local gram = core.skill(actor, "gramarye")
        local scale = formulas.scaling_factor(core.stat(actor, "perception"))
        local dur = services.random.native_float(
            ((204.85 + (sc * 67.12)) + (gram * 97.85)) * scale,
            ((398.55 + (sc * 102.35)) + (gram * 218.53)) * scale
        )
        local eff = DODGE_EFFECT_BY_SPELL_COUNT[sc]
        if eff then
            core.add_effect(actor, eff, dur)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.commune_with_nature",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local sc = core.spell_count(actor, "ARVORE")
        local gram = core.skill(actor, "gramarye")
        local scale = formulas.scaling_factor(core.stat(actor, "perception"))
        local mult = formulas.paraclesian_post_threshold_doubler(actor, 1)
        local dur = services.random.native_float(
            ((228.45 + (sc * 25.48)) + (gram * 81.65)) * scale * mult,
            ((492.85 + (sc * 59.42)) + (gram * 149.53)) * scale * mult
        )
        core.add_effect(actor, "natures_commune", dur)
        core.remove_morale(actor, "morale_forest_unity")
        local bonus = math.floor(((5 + (sc / 3)) * scale) * mult)
        core.add_morale(actor, "morale_forest_unity", bonus, 40, math.floor(dur), math.floor(dur / 2))
        return true
    end,
})

for _, spec in ipairs({
    { "xedra:paraclesians.completed_roll_remainder_elemental_recipe", "These are all the ways you can alter these elements now.", "neutral" },
    { "xedra:paraclesians.succesful_roll_remainder_elemental_recipe", "You learn how to alter an element.", "neutral" },
    { "xedra:paraclesians.successful_roll_remainder_gossamer_recipe", "Your dreams have revealed to you a recipe for gossamer raiment.", "good" },
}) do
    hooks.define({
        id = spec[1],
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            core.msg(spec[2], spec[3], core.resolve_actor(p))
            return true
        end,
    })
end

hooks.define({
    id = "xedra:paraclesians.cannot_use_purifier",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_any_trait(actor, PARACLESIAN_TRAITS) then
            return core.deact_char(actor, "eoc_deact:EOC_PARACLESIANS_CANNOT_USE_PURIFIER")
        end
        core.adjust_vitamin(actor, "mutagen_human", 0, "=")
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.paraclesian_gossamer_recipes",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p) return can_learn_gossamer(core.resolve_actor(p)) end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not can_learn_gossamer(actor) then
            return false
        end
        core.add_effect(actor, "effect_paraclesian_learned_gossamer", services.random.native_int(0, 864000) + 345600)
        if grant_random_missing_recipe(actor, GOSSAMER_RECIPES) then
            hooks.call("xedra:paraclesians.successful_roll_remainder_gossamer_recipe", { actor = actor })
        end
        return true
    end,
})

-- Sylph and Undine

for _, spec in ipairs({
    {
        id = "xedra:paraclesians.sylph_goblin_fruit",
        cond = function(a) return is_outside(a) and (core.weather_val("windpower") >= 15 or core.creature_z(a) >= 1) end,
        ok = function(a) core.spawn_item(a, "spell_spawned_goblin_fruit_sylph", 1, true, false, nil) end,
        msg = "You must have a strong enough wind or be above ground level to call forth a goblin fruit.",
        kind = "bad",
    },
    {
        id = "xedra:paraclesians.sylph_massive_lightning_bolt",
        cond = is_outside,
        ok = function(a) core.cast_spell(a, "sylph_massive_lightning_bolt_spell_real", false, { targeted = true }) end,
        msg = "You must be outdoors to cast Fist of Heaven's Fury.",
        kind = "bad",
    },
    {
        id = "xedra:paraclesians.sylph_reveal_overmap",
        cond = is_outside,
        ok = function(a) core.cast_spell(a, "sylph_reveal_overmap_spell_real", false) end,
        msg = "You must be outdoors to cast Like a Bird on the Wing.",
        kind = "bad",
    },
    {
        id = "xedra:paraclesians.sylph_wind_attunement_check",
        cond = function(a) return is_outside(a) and core.creature_z(a) >= 3 end,
        ok = function(a) core.cast_spell(a, "sylph_wind_translocation_attune_real", false, { targeted = true }) end,
        msg = "You must be outdoors and high above the earth to cast this spell.",
        kind = "mixed",
    },
    {
        id = "xedra:paraclesians.sylph_wind_translocate_check",
        cond = function(a) return is_outside(a) and (core.creature_z(a) >= 3 or core.weather_val("windpower") >= 20) end,
        ok = function(a) core.cast_spell(a, "paraclesian_translocate", false) end,
        msg = "You must be outdoors and in a strong wind or high above the earth to translocate.",
        kind = "mixed",
    },
    {
        id = "xedra:paraclesians.undine_goblin_fruit",
        cond = function(a) return hooks.query("xedra:paraclesians.undine_close_to_or_in_water", { actor = a }) == true end,
        ok = function(a) core.spawn_item(a, "spell_spawned_goblin_fruit_undine", 1, true, false, nil) end,
        msg = "You must be standing in water or near a large body of water to call forth a goblin fruit.",
        kind = "bad",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            if spec.cond(actor) then
                spec.ok(actor)
                return true
            end
            core.msg(spec.msg, spec.kind, actor)
            return false
        end,
    })
end

for _, hook_id in ipairs({
    "xedra:paraclesians.sylph_lightning_melee_attacks_melee_character",
    "xedra:paraclesians.sylph_lightning_melee_attacks_melee_monster",
}) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p)
            local actor = core.resolve_actor(p)
            return actor ~= nil and core.has_trait_bool(actor, "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE")
        end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if actor and core.has_trait_bool(actor, "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE") then
                services.spells.set_mana_raw(actor, math.floor(core.mana(actor, "current") - 3))
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "xedra:paraclesians.undine_close_to_or_in_water",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        return core.var_num(actor, "undine_is_connected_to_waters") == 1
            or hooks.query("xedra:paraclesians.check_undine_in_water", { actor = actor }) == true
    end,
})

hooks.define({
    id = "xedra:paraclesians.undine_drag_inward_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local spell_id = DRAG_INWARD_SPELLS[core.spell_level(actor, "undine_drag_inward_spell")]
        if spell_id then
            core.cast_spell(actor, spell_id, false, { targeted = true })
        end
        return true
    end,
})

for _, spec in ipairs({
    {
        hook = "xedra:paraclesians.undine_learn_foul_water",
        trait = "FOUL_WATER",
        recipes = { "water_from_water_clean", "water_clean_from_water" },
        msg = "Drawn from some atavistic well, knowledge of how to turn foul water into clean, pure water, and vice versa, fills your mind.",
    },
    {
        hook = "xedra:paraclesians.undine_learn_liquid_to_water",
        trait = "LIQUID_TO_WATER",
        recipes = { "water_from_liquid", "water_clean_from_water" },
        msg = "Drawn from some atavistic well, knowledge of how to turn various other liquids directly into water fills your mind.",
    },
    {
        hook = "xedra:paraclesians.undine_learn_saltwater_to_freshwater",
        trait = "SALTWATER_TO_FRESHWATER",
        recipes = { "salt_water_from_water", "water_from_salt_water" },
        msg = "Drawn from some atavistic well, knowledge of how to turn fresh water into salt water, and vice versa, fills your mind.",
    },
}) do
    hooks.define({
        id = spec.hook,
        kind = "action",
        params = { actor = "creature?", trait = "string?" },
        when = function(p) return p.trait == spec.trait end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if actor and p.trait == spec.trait then
                for _, rid in ipairs(spec.recipes) do
                    core.learn_recipe(actor, rid)
                end
                core.msg(spec.msg, "good", actor)
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "xedra:paraclesians.undine_warp_pool_bottom_floor",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.at_om_location(actor, "undine_warp_pool_warper")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (actor and core.at_om_location(actor, "undine_warp_pool_warper")) then
            return false
        end
        local loc = core.find_location(actor, { terrain = "lake", match = "PREFIX" }, { z = 0, search_range = 400, random = true })
        if loc then
            core.set_global("undine_pool_lake_port", loc)
        end
        core.notice("You swim down and down, further and further, until you're no longer sure which way is up.  You're in total darkness, still swimming, when you see a light up ahead.  With a goal at last in reach, you swim toward it as the light broadens and expands and, finally, you breach the water's surface.", actor)
        if loc then
            core.teleport_actor(actor, loc, { force = true })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.undine_water_form_traits_lose_water",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.has_trait_bool(actor, "UNDINE_WATER_FORM_TRAITS")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_trait_bool(actor, "UNDINE_WATER_FORM_TRAITS") then
            core.set_char_val_extra(actor, "thirst", 4, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.undine_water_push_away",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local num = 1 + (2 * core.has_trait(actor, "THRESH_UNDINE"))
        if core.has_trait_bool(actor, "UNDINE_WATER_PUSH_AWAY") and services.random.native_probability(num, 40) then
            core.cast_spell(actor, "undine_water_push_away", false)
            core.cast_spell(actor, "undine_water_push_away", false)
            return true
        end
        return false
    end,
})

-- Weather control

hooks.define({
    id = "xedra:paraclesians.call_next_weather",
    kind = "action",
    params = { actor = "creature?" },
    run = function()
        services.weather.request_update()
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.weather_control_lose_effect_reset_variables",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p) return p.effect == "effect_controlling_weather" end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and p.effect == "effect_controlling_weather" then
            core.set_var(actor, "weather_change_limit", 0)
            core.schedule(3, "xedra:paraclesians.weather_control_downgrade", { actor = actor })
            return true
        end
        return false
    end,
})

local WEATHER_TRANSITIONS = {
    { "xedra:paraclesians.weather_control_light_drizzle_to_drizzle", "magic_weather_light_drizzle", "magic_weather_drizzle", "ge", 2, false, "The rain picks up.", "xedra:paraclesians.weather_control_drizzle_to_rain" },
    { "xedra:paraclesians.weather_control_drizzle_to_rain", "magic_weather_drizzle", "magic_weather_rain", "ge", 3, false, "The rain falls steadily now.", "xedra:paraclesians.weather_control_rain_to_rainstorm" },
    { "xedra:paraclesians.weather_control_rain_to_rainstorm", "magic_weather_rain", "magic_weather_rainstorm", "ge", 4, false, "The rain falls in lashing sheet.", "xedra:paraclesians.weather_control_rainstorm_to_thunderstorm" },
    { "xedra:paraclesians.weather_control_rainstorm_to_thunderstorm", "magic_weather_rainstorm", "magic_weather_thunder", "ge", 5, false, "Thunder rumbles amid the driving rain.", "xedra:paraclesians.weather_control_thunderstorm_to_lightningstorm" },
    { "xedra:paraclesians.weather_control_thunderstorm_to_lightningstorm", "magic_weather_thunder", "magic_weather_lightning", "ge", 6, false, "The sky is continually illuminated by flashing lightning.", nil },
    { "xedra:paraclesians.weather_control_flurries_to_snowing", "magic_weather_flurries", "magic_weather_snowing", "ge", 3, false, "Snow falls steadily now.", "xedra:paraclesians.weather_control_snowing_to_snowstorm" },
    { "xedra:paraclesians.weather_control_snowing_to_snowstorm", "magic_weather_snowing", "magic_weather_snowstorm", "ge", 5, false, "Snow falls thickly, obscuring your vision.", nil },
    { "xedra:paraclesians.weather_control_lightningstorm_to_thunderstorm", "magic_weather_lightning", "magic_weather_thunder", "le", 5, true, nil, "xedra:paraclesians.weather_control_thunderstorm_to_rainstorm" },
    { "xedra:paraclesians.weather_control_thunderstorm_to_rainstorm", "magic_weather_thunder", "magic_weather_rainstorm", "le", 4, true, nil, "xedra:paraclesians.weather_control_rainstorm_to_rain" },
    { "xedra:paraclesians.weather_control_rainstorm_to_rain", "magic_weather_rainstorm", "magic_weather_rain", "le", 3, true, nil, "xedra:paraclesians.weather_control_rain_to_drizzle" },
    { "xedra:paraclesians.weather_control_rain_to_drizzle", "magic_weather_rain", "magic_weather_drizzle", "le", 2, true, nil, "xedra:paraclesians.weather_control_drizzle_to_light_drizzle" },
    { "xedra:paraclesians.weather_control_drizzle_to_light_drizzle", "magic_weather_drizzle", "magic_weather_light_drizzle", "le", 1, true, nil, "xedra:paraclesians.weather_control_light_drizzle_to_nothing" },
    { "xedra:paraclesians.weather_control_light_drizzle_to_nothing", "magic_weather_light_drizzle", nil, "le", 0, false, nil, nil },
    { "xedra:paraclesians.weather_control_snowstorm_to_snowing", "magic_weather_snowstorm", "magic_weather_snowing", "le", 4, true, nil, "xedra:paraclesians.weather_control_snowing_to_flurries" },
    { "xedra:paraclesians.weather_control_snowing_to_flurries", "magic_weather_snowing", "magic_weather_flurries", "le", 2, true, nil, "xedra:paraclesians.weather_control_flurries_to_nothing" },
    { "xedra:paraclesians.weather_control_flurries_to_nothing", "magic_weather_flurries", nil, "le", 0, false, nil, nil },
}

for _, tr in ipairs(WEATHER_TRANSITIONS) do
    local hook_id, from_var, to_var, cmp, limit, slow_fade, msg, next_hook =
        tr[1], tr[2], tr[3], tr[4], tr[5], tr[6], tr[7], tr[8]

    local function matches(actor)
        if not actor or core.global_num(from_var) ~= 1 then
            return false
        end
        local wlim = core.var_num(actor, "weather_change_limit")
        return (cmp == "ge") and (wlim >= limit) or (wlim <= limit)
    end

    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p) return matches(core.resolve_actor(p)) end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not matches(actor) then
                return false
            end
            if msg and is_outside(actor) then
                core.msg(msg, "neutral", actor)
            end
            core.set_global(from_var, 0)
            if to_var then
                core.set_global(to_var, 1)
            end
            hooks.call("xedra:paraclesians.call_next_weather", { actor = actor })
            schedule_weather_step(actor, next_hook, slow_fade)
            return true
        end,
    })
end

for _, spec in ipairs({
    {
        id = "xedra:paraclesians.weather_control_above_freezing_initiate",
        var = "magic_weather_light_drizzle",
        msg_not_cloudy = "As the clouds roll in, drops of rain begin to fall.",
        msg_cloudy = "The clouds churn as drops of rain begin to fall.",
        next_hook = "xedra:paraclesians.weather_control_light_drizzle_to_drizzle",
    },
    {
        id = "xedra:paraclesians.weather_control_below_freezing_initiate",
        var = "magic_weather_flurries",
        msg_not_cloudy = "The sky clouds over as snow begins to drift down.",
        msg_cloudy = "Snow slowly begins to drift down from the clouds above.",
        next_hook = "xedra:paraclesians.weather_control_flurries_to_snowing",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            local not_cloudy = core.weather_id() ~= "cloudy"
            core.msg(not_cloudy and spec.msg_not_cloudy or spec.msg_cloudy, "neutral", actor)
            core.set_global(spec.var, 1)
            hooks.call("xedra:paraclesians.call_next_weather", { actor = actor })
            schedule_weather_step(actor, spec.next_hook, false)
            return not_cloudy
        end,
    })
end

hooks.define({
    id = "xedra:paraclesians.weather_control_above_freezing_downgrade",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and not core.has_effect(actor, "effect_controlling_weather")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor or core.has_effect(actor, "effect_controlling_weather") then
            return false
        end
        core.remove_effect(actor, "effect_controlling_weather_rains")
        core.remove_effect(actor, "effect_controlling_weather_rainstorm")
        local nxt = RAIN_STAGE_DOWN[core.weather_id()]
        if nxt then
            hooks.call(nxt, { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.weather_control_below_freezing_downgrade",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and not core.has_effect(actor, "effect_controlling_weather")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor or core.has_effect(actor, "effect_controlling_weather") then
            return false
        end
        local nxt = SNOW_STAGE_DOWN[core.weather_id()]
        if nxt then
            hooks.call(nxt, { actor = actor })
        end
        return true
    end,
})

for _, spec in ipairs({
    {
        id = "xedra:paraclesians.weather_control_above_freezing",
        active_map = RAIN_STAGE_DOWN,
        up_map = RAIN_STAGE_UP,
        init_hook = "xedra:paraclesians.weather_control_above_freezing_initiate",
    },
    {
        id = "xedra:paraclesians.weather_control_below_freezing",
        active_map = SNOW_STAGE_DOWN,
        up_map = SNOW_STAGE_UP,
        init_hook = "xedra:paraclesians.weather_control_below_freezing_initiate",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            local cur = core.weather_id()
            if not spec.active_map[cur] then
                hooks.call(spec.init_hook, { actor = actor })
                return true
            end
            local nxt = spec.up_map[cur]
            if nxt then
                hooks.call(nxt, { actor = actor })
            end
            return false
        end,
    })
end

for _, spec in ipairs({
    { "xedra:paraclesians.weather_control_downgrade", "xedra:paraclesians.weather_control_above_freezing_downgrade", "xedra:paraclesians.weather_control_below_freezing_downgrade" },
    { "xedra:paraclesians.weather_control_initiate", "xedra:paraclesians.weather_control_above_freezing", "xedra:paraclesians.weather_control_below_freezing" },
}) do
    hooks.define({
        id = spec[1],
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            local above = core.weather_val("temperature") > FREEZING_TEMP_K
            hooks.call(above and spec[2] or spec[3], { actor = actor })
            return above
        end,
    })
end
