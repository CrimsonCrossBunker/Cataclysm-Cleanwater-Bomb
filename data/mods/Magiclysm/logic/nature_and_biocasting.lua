-- Magiclysm animist, biomancer, druid, and school perk hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local EIGHT_SCHOOLS = {
    "ANIMIST", "BIOMANCER", "DRUID", "EARTHSHAPER",
    "KELVINIST", "MAGUS", "STORMSHAPER", "TECHNOMANCER",
}

local SLOW_BLEEDING_TIERS = {
    { 15, "effect_biomancer_slow_bleeding_03" },
    { 8, "effect_biomancer_slow_bleeding_02" },
    { 0, "effect_biomancer_slow_bleeding_01" },
}

local DRUID_BOOST_1_TER = {
    t_grass = true, t_grass_white = true, t_moss = true,
    t_moss_underground = true, t_forestfloor = true,
}

local DRUID_BOOST_2_TER = {
    t_grass_tall = true, t_grass_long = true, t_bamboo = true, t_bamboo_harvested = true,
}

local DRUID_BOOST_5_TER = {
    t_tree_young = true, t_mega_fern = true, t_fungus_colony = true,
}

local function define_boost_step(hook_id, cond_fn, value)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        when = function(p)
            return cond_fn(p.actor)
        end,
        run = function(p)
            if cond_fn(p.actor) then
                MH.set_var(p.actor, "level_boost", value)
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "magiclysm:earthshaper_druid.animist_slow_food_rotting_spell_item",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        MH.set_item_flag(p.target_item, "IRRADIATED", true)
        MH.set_item_flag(p.target_item, "NO_PARASITES", true)
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.animist_slow_food_rotting_spell",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not p.actor then
            return false
        end
        local candidates = {}
        for _, item in ipairs(MH.carried_items(p.actor)) do
            local ir = services.items.snapshot(item)
            local cat = ir and ir.ok and ir.value and ir.value.category and ir.value.category.id or nil
            if cat == "food" or cat == "drink" then
                candidates[#candidates + 1] = item
            end
        end
        if #candidates > 0 then
            local r = services.inventory.choose_many(p.actor, candidates)
            for _, item in ipairs((r and r.ok and r.value and r.value.items) or {}) do
                hooks.call("magiclysm:earthshaper_druid.animist_slow_food_rotting_spell_item", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.animist_spirit_walking",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local dur = (30 + (MH.spell_level(p.actor, "animist_spirit_walking") * 3))
            * MH.jm_proficiency_modifier(p.actor, "prof_magic_enhancement")
        MH.add_effect(p.actor, "effect_spirit_walking", dur)
        MH.add_effect(p.actor, "incorporeal", dur)
        MH.grant_mutation(p.actor, "ANIMIST_BODY_OF_SPIRIT_APPEARANCE")
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.animist_spirit_walking_lose_appearance",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    when = function(p)
        return p.effect == "effect_spirit_walking"
    end,
    run = function(p)
        if p.effect == "effect_spirit_walking" then
            MH.lose_trait(p.actor, "ANIMIST_BODY_OF_SPIRIT_APPEARANCE")
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.archmage_benefits_progressive_school_difficulty_reductions",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        for _, school_id in ipairs(EIGHT_SCHOOLS) do
            local sgid = MH.safe_id("mutation", school_id)
            if sgid then
                local reduction = math.max(-MH.trunc_div(MH.school_level_sum(p.actor, school_id) / 75), -6)
                MH.adjust_casting(p.actor, "difficulty", reduction, { school = sgid })
            end
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.biomancer_baleful_polymorph_npcs",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        if not p.actor then
            return false
        end
        local caster = p.caster or p.target or p.actor
        local lvl = MH.spell_level(caster, "biomancer_baleful_polymorph")
        local mod = MH.jm_npc_transform_damage_mod(caster)
        local lower = ((lvl * 1.5) + 10) * mod
        local upper = ((lvl * 3.6) + 25) * mod
        local dmg = services.random.native_float(lower, upper)
        MH.set_var(p.actor, "baleful_polymorph_damage", dmg)
        local hp_sum = (
            MH.char_hp(p.actor, "arm_l")
            + MH.char_hp(p.actor, "arm_r")
            + MH.char_hp(p.actor, "leg_l")
            + MH.char_hp(p.actor, "leg_r")
            + MH.char_hp(p.actor, "torso")
            + MH.char_hp(p.actor, "head")
        ) / 3
        MH.set_var(p.actor, "health_comparison", hp_sum)
        if MH.var_num(p.actor, "baleful_polymorph_damage") > MH.var_num(p.actor, "health_comparison")
            and not MH.has_trait(p.actor, "BIOMANCER_NPC_WRETCH_POLYMORPH") then
            services.messages.add(
                MH.expand_template("<u_name> transforms into a fleshwarped wretch.", {
                    ["<u_name>"] = MH.creature_name(p.actor),
                }),
                "neutral"
            )
            MH.grant_mutation(p.actor, "BIOMANCER_NPC_WRETCH_POLYMORPH")
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.biomancer_slow_bleeding",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not MH.char_has_flag(p.actor, "BLOCK_SUPERNATURAL_HEALING") then
            local lvl = MH.spell_level(p.actor, "biomancer_slow_bleeding")
            local dur = ((lvl * 360) + 900) * MH.jm_proficiency_modifier(p.actor, "prof_magic_enhancement")
            for _, entry in ipairs(SLOW_BLEEDING_TIERS) do
                if lvl >= entry[1] then
                    MH.add_effect(p.actor, entry[2], dur)
                    break
                end
            end
            return true
        end
        services.messages.add(services.translate("Your healing spell has no effect!"), "bad")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.druid_shifter_raven_form_ascend",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.is_outside(p.actor) then
            local up = MH.find_location(p.actor, nil, nil, nil, { outdoor_only = true }, { dz = 1 }, false)
            services.messages.add(services.translate("Your wings carry you upward."), "good")
            MH.teleport(p.actor, up)
            return true
        end
        services.messages.add(services.translate("You cannot fly up with a ceiling above you!"), "bad")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.druid_traverse_the_wilds_remover",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_druid_traverse_the_wilds")
            and (not MH.is_outside(p.actor)
                or (not MH.char_terrain_has_flag(p.actor, "SHRUB")
                    and not MH.char_terrain_has_flag(p.actor, "DIGGABLE")
                    and not MH.char_terrain_has_flag(p.actor, "YOUNG"))
                or MH.char_near_om_loc(p.actor, "road", 1))
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_druid_traverse_the_wilds")
            and (not MH.is_outside(p.actor)
                or (not MH.char_terrain_has_flag(p.actor, "SHRUB")
                    and not MH.char_terrain_has_flag(p.actor, "DIGGABLE")
                    and not MH.char_terrain_has_flag(p.actor, "YOUNG"))
                or MH.char_near_om_loc(p.actor, "road", 1)) then
            MH.remove_effect(p.actor, "effect_druid_traverse_the_wilds")
            services.messages.add(services.translate("As you approach civilization, your spell fades."), "bad")
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.druid_waterwalking_removere",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_item(p.actor, "aura_druid_waterwalk") and not MH.char_terrain_has_flag(p.actor, "LIQUID")
    end,
    run = function(p)
        if MH.has_item(p.actor, "aura_druid_waterwalk") and not MH.char_terrain_has_flag(p.actor, "LIQUID") then
            MH.remove_item_type(p.actor, "aura_druid_waterwalk")
            services.messages.add(services.translate("As you leave the water, your spell fades."), "bad")
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.druid_water_walking",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if MH.char_terrain_has_flag(p.actor, "LIQUID") then
            MH.cast_spell(p.actor, "druid_water_walking_real", { hit_self = true })
            return true
        end
        services.messages.add(services.translate("You must be standing on water to cast Water Strider's Walk"), "bad")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.animist_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "ANIMIST")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "ANIMIST") then
            MH.apply_school_level_boost(p.actor, "ANIMIST", MH.field_strength(p.actor, "fd_blood"))
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.biomancer_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "BIOMANCER")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "BIOMANCER") then
            MH.apply_school_level_boost(p.actor, "BIOMANCER", math.max(0, MH.effect_intensity(p.actor, "biomancer_cl_booster_effect")))
        end
    end,
})

define_boost_step("magiclysm:earthshaper_druid.druid_caster_level_boost_1", function(a)
    return DRUID_BOOST_1_TER[MH.char_terrain_id(a) or ""] == true
end, 1)

define_boost_step("magiclysm:earthshaper_druid.druid_caster_level_boost_2", function(a)
    return DRUID_BOOST_2_TER[MH.char_terrain_id(a) or ""] == true
end, 2)

define_boost_step("magiclysm:earthshaper_druid.druid_caster_level_boost_3", function(a)
    local tid = MH.char_terrain_id(a)
    return MH.char_terrain_has_flag(a, "SHRUB") or tid == "t_bamboo_long" or tid == "t_bamboo_tall"
end, 3)

define_boost_step("magiclysm:earthshaper_druid.druid_caster_level_boost_5", function(a)
    return DRUID_BOOST_5_TER[MH.char_terrain_id(a) or ""] == true
end, 5)

hooks.define({
    id = "magiclysm:earthshaper_druid.druid_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "DRUID")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "DRUID") then
            MH.set_var(p.actor, "level_boost", 0)
            hooks.call("magiclysm:earthshaper_druid.druid_caster_level_boost_1", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.druid_caster_level_boost_2", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.druid_caster_level_boost_3", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.druid_caster_level_boost_5", { actor = p.actor })
            local capped = MH.jm_limit_caster_level_boost(MH.var_num(p.actor, "level_boost"), MH.school_level(p.actor, "DRUID"))
            local dg = MH.safe_id("mutation", "DRUID")
            if dg then
                services.spells.set_school_level_adjustment(p.actor, dg, capped)
            end
        end
    end,
})

MH.define_perk_level_up("magiclysm:earthshaper_druid.perk_caster_level_up_animist", "perk_caster_level_up_animist", "ANIMIST")

MH.define_perk_level_up("magiclysm:earthshaper_druid.perk_caster_level_up_biomancer", "perk_caster_level_up_biomancer", "BIOMANCER")

MH.define_perk_level_up("magiclysm:earthshaper_druid.perk_caster_level_up_druid", "perk_caster_level_up_druid", "DRUID")

MH.define_perk_level_up("magiclysm:earthshaper_druid.perk_caster_level_up_earthshaper", "perk_caster_level_up_earthshaper", "EARTHSHAPER")
