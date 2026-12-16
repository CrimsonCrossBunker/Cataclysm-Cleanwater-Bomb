local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local weather_glamour = require("logic.shared.weather_glamour")

local services = ccb.services

local FREEZING_TEMP_K = (((31 - 32) * 5) / 9) + 273.15

local ALCHEMY_WAKE_TRAITS = {
    "perk_ALCHEMY1",
    "perk_ALCHEMY2",
    "perk_ALCHEMY3",
    "perk_ALCHEMY3_COLD_IRON",
    "perk_ALCHEMY4",
    "perk_ALCHEMY5",
}

local ALCHEMY_TIERS = {
    {
        hook = "xedra:hedge_magic.alchemy1",
        traits = { "perk_ALCHEMY1" },
        dur = 86400,
        recipes = {
            "extra_str_aspirin",
            "blackout_rage_drink",
            "sixdust",
            "small_blessing_brigit",
        },
    },
    {
        hook = "xedra:hedge_magic.alchemy2",
        traits = { "perk_ALCHEMY2" },
        dur = 172800,
        fallback = "xedra:hedge_magic.alchemy1",
        recipes = {
            "prophets_lsd",
            "truckers_stamina_pills",
            "spiritshow_dust",
            "charm_of_marzanna",
            "gold_small_from_lead_with_alchemy",
            "väinämöinens_kantele_imitation",
        },
    },
    {
        hook = "xedra:hedge_magic.alchemy3",
        traits = { "perk_ALCHEMY3" },
        dur = 345600,
        fallback = "xedra:hedge_magic.alchemy2",
        recipes = {
            "feline_periapta",
            "lupine_periapta",
            "cephalopod_periapta",
            "plant_periapta",
            "scorpion_periapta",
            "butterfly_periapta",
            "spider_periapta",
            "cold_iron_ingot",
        },
    },
    {
        hook = "xedra:hedge_magic.alchemy3_cold_iron",
        traits = { "perk_ALCHEMY3", "perk_ALCHEMY3_COLD_IRON" },
        dur = 345600,
        fallback = "xedra:hedge_magic.alchemy3",
        recipes = {
            "cold_iron_knife",
            "cold_iron_arming_sword",
            "cold_iron_warhammer",
            "cold_iron_battleaxe",
            "blood_of_saints",
        },
    },
    {
        hook = "xedra:hedge_magic.alchemy4",
        traits = { "perk_ALCHEMY4" },
        dur = 691200,
        fallback = "xedra:hedge_magic.alchemy3_cold_iron",
        recipes = {
            "life_extension_potion",
            "gender_potion",
            "potion_strength",
            "potion_dex",
            "hares_leap_potion",
            "nether_snare",
        },
    },
    {
        hook = "xedra:hedge_magic.alchemy5",
        traits = { "perk_ALCHEMY5" },
        dur = 1382400,
        fallback = "xedra:hedge_magic.alchemy4",
        recipes = {
            "plant_imbuement",
            "earth_imbuement",
            "water_imbuement",
            "air_imbuement",
            "fire_imbuement",
            "doll_imbuement",
        },
    },
}

local function is_outside(actor)
    local cs = core.creature_snap(actor)
    return cs ~= nil and cs.outside == true
end

local function has_all_traits(actor, traits)
    for _, trait_id in ipairs(traits) do
        if not core.has_trait_bool(actor, trait_id) then
            return false
        end
    end
    return true
end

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

local function item_condition_damaged(item)
    local snap = core.item_snap(item)
    local cond = snap and snap.condition
    if not cond then
        return false
    end
    local max_dmg = cond.max_damage or 0
    local cur_hp = max_dmg - (cond.damage or 0)
    return cur_hp < (max_dmg * 0.9)
end

-- Alchemy

hooks.define({
    id = "xedra:hedge_magic.succesful_roll_remainder_alchemy",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.msg("As you wake up from vivid dreams, you realize your subconscious has revealed to you a new secret of alchemy.", "neutral", core.resolve_actor(p))
        return true
    end,
})

for _, tier in ipairs(ALCHEMY_TIERS) do
    local function can_roll(actor)
        return actor ~= nil
            and has_all_traits(actor, tier.traits)
            and not core.has_effect(actor, "mental_exhaustion")
    end

    hooks.define({
        id = tier.hook,
        kind = "action",
        params = { actor = "creature?" },
        when = tier.fallback == nil and function(p)
            return can_roll(core.resolve_actor(p))
        end or nil,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            if can_roll(actor) then
                if grant_random_missing_recipe(actor, tier.recipes) then
                    hooks.call("xedra:hedge_magic.succesful_roll_remainder_alchemy", { actor = actor })
                end
                core.add_effect(actor, "mental_exhaustion", tier.dur, nil, 1)
                return true
            end
            if tier.fallback then
                hooks.call(tier.fallback, { actor = actor })
            end
            return false
        end,
    })
end

hooks.define({
    id = "xedra:hedge_magic.xe_alchemy_perk_wake_up_run",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil
            and not core.has_effect(actor, "mental_exhaustion")
            and core.has_any_trait(actor, ALCHEMY_WAKE_TRAITS)
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor
            or core.has_effect(actor, "mental_exhaustion")
            or not core.has_any_trait(actor, ALCHEMY_WAKE_TRAITS)
        then
            return false
        end
        if core.has_trait_bool(actor, "perk_ALCHEMY5") then
            hooks.call("xedra:hedge_magic.alchemy5", { actor = actor })
        elseif core.has_trait_bool(actor, "perk_ALCHEMY4") then
            hooks.call("xedra:hedge_magic.alchemy4", { actor = actor })
        elseif core.has_trait_bool(actor, "perk_ALCHEMY3") and core.has_trait_bool(actor, "perk_ALCHEMY3_COLD_IRON") then
            hooks.call("xedra:hedge_magic.alchemy3_cold_iron", { actor = actor })
        elseif core.has_trait_bool(actor, "perk_ALCHEMY3") then
            hooks.call("xedra:hedge_magic.alchemy3", { actor = actor })
        elseif core.has_trait_bool(actor, "perk_ALCHEMY2") then
            hooks.call("xedra:hedge_magic.alchemy2", { actor = actor })
        else
            hooks.call("xedra:hedge_magic.alchemy1", { actor = actor })
        end
        return true
    end,
})

-- Castable hedge magic spells & weapon charms

hooks.define({
    id = "xedra:hedge_magic.hedge_bless_steel_weapon_attacks_check_damage",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    when = function(p)
        return item_condition_damaged(core.resolve_target(p))
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        local item = core.resolve_target(p)
        if item and item_condition_damaged(item) then
            core.set_item_flag(item, "BLESSED_WEAPON", false)
            core.set_item_flag(item, "HEDGE_ENCHANTED", false)
            core.msg("You no longer feel a sense of purity from your weapon", "bad", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_blessed_weapon_lose_charm",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.wielded_has_flag(actor, "HEDGE_ENCHANTED")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.wielded_has_flag(actor, "HEDGE_ENCHANTED") then
            core.run_inv_items(actor, "random", nil, { { wielded_only = true } }, function(it)
                hooks.call("xedra:hedge_magic.hedge_bless_steel_weapon_attacks_check_damage", {
                    actor = actor,
                    item = it,
                })
            end)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_bless_steel_weapon_effect",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local item = core.resolve_target(p)
        if item then
            core.set_item_flag(item, "BLESSED_WEAPON", true)
            core.set_item_flag(item, "HEDGE_ENCHANTED", true)
            core.msg("You pass the weapon through the candleflame after rubbing the mixture of salt and herbs on it while slowly reciting the words of the charm, and when you have finished you feel a sense of surety while holding it", "good", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_bless_steel_weapon",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.run_inv_items(actor, "random", nil, { { wielded_only = true } }, function(it)
                hooks.call("xedra:hedge_magic.hedge_bless_steel_weapon_effect", {
                    actor = actor,
                    item = it,
                })
            end)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_chicken_sacrifice_make_rain_caster",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            weather_glamour.begin_weather_stage_control(actor, {
                limit = 3,
                stage_lo = 120,
                stage_hi = 480,
                weather_effect = "effect_controlling_weather_rains",
                message = "With a quick cut, you slice the chicken's throat and, as you gut it and fill the corpse with the herbs, honey, and milk, you recite the names of the angels seven times.",
                dur_lo = 1800,
                dur_hi = 10800,
            })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_chicken_sacrifice_make_rain",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = core.resolve_actor(p)
        local caster = core.resolve_target(p)
        if core.weather_val("temperature") > FREEZING_TEMP_K then
            if victim then
                core.kill_creature(victim)
            end
            hooks.call("xedra:hedge_magic.hedge_chicken_sacrifice_make_rain_caster", { actor = caster or victim })
            return true
        end
        core.msg("With a quick cut, you slice the chicken's throat and, as you gut it and fill the corpse with the herbs, honey, and milk, you recite the names of the angels seven times.  Despite the sacrifice, nothing happens.  The temperature must be above freezing to call the rains.", "bad", caster or victim)
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_clairvoyance_cone",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.add_effect(actor, "bleed", 300, "head", 1)
        core.set_char_hp(actor, "head", 1, "-=")
        core.cast_spell(actor, "hedge_clairvoyance_cone_real", false, { targeted = true })
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_hide_in_forest",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if is_outside(actor) and (core.at_om_location(actor, "forest_thick") or core.at_om_location(actor, "forest")) then
            core.grant_trait(actor, "HEDGE_FOREST_BUSH_SHAPE")
            return true
        end
        core.msg("Without being in a forest, the charm has no effect.", "neutral", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_light_fire_activate",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        core.activate_item_action(core.resolve_target(p), core.resolve_actor(p), "firestarter")
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_light_fire",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.spawn_item(actor, "hedge_fire_starter", 1, false, false, nil)
        core.run_inv_items(actor, "random", nil, { { id = "hedge_fire_starter" } }, function(it)
            hooks.call("xedra:hedge_magic.hedge_light_fire_activate", { actor = actor, item = it })
        end)
        core.remove_item(actor, "hedge_fire_starter")
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_make_plants_grow_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local hour = (services.turn() % 86400) / 3600
        if hour > 11 and hour < 13 then
            core.cast_spell(actor, "hedge_make_plants_grow_real", false)
            return true
        end
        core.msg("You must complete the charm within one hour of noon for it to be effective.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_make_plants_grow",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            hooks.call("xedra:hedge_magic.hedge_make_plants_grow_2", { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_prevent_wild_animal_attacks",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return core.resolve_actor(p) ~= nil
    end,
    run = function(p)
        local victim = core.resolve_actor(p)
        if not victim then
            return false
        end
        core.set_char_val_extra(victim, "morale", 50, "-=")
        core.set_char_val_extra(victim, "anger", 50, "-=")
        core.add_effect(victim, "effect_hedge_prevent_wild_animal_attacks", services.random.native_float(300, 900))
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_prevent_wild_animal_attacks_exploit_preventer",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.has_effect(actor, "effect_hedge_prevent_wild_animal_attacks")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_effect(actor, "effect_hedge_prevent_wild_animal_attacks") then
            core.set_char_val_extra(actor, "anger", 100, "+=")
            core.remove_effect(actor, "effect_hedge_prevent_wild_animal_attacks")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_scare_shabriri",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        local victim = core.resolve_actor(p)
        return victim ~= nil and core.has_species(victim, "SHABRIRI")
    end,
    run = function(p)
        local victim = core.resolve_actor(p)
        if victim and core.has_species(victim, "SHABRIRI") then
            core.set_char_val_extra(victim, "morale", 200, "-=")
            core.set_char_val_extra(victim, "anger", 200, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_stunning_spell",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if is_outside(actor) then
            core.cast_spell(actor, "hedge_stunning_spell_real", false, { targeted = true })
            return true
        end
        core.msg("You must be outside to use the charm.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_walk_on_water",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if core.char_terrain_has_flag(actor, "SWIMMABLE") then
            core.msg("You drop the bark on the water and recite the words of the charm, and as you take your first step, the water feels firm under your feet.", "good", actor)
            core.add_effect(actor, "effect_hedge_walk_on_water", 1)
            return true
        end
        core.msg("You must be standing on water or the charm will have no effect.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_walk_on_water_continuance_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if core.char_terrain_has_flag(actor, "SWIMMABLE") then
            local dur = core.effect_dur(actor, "effect_hedge_walk_on_water", "") <= 2 and 2 or 1
            core.add_effect(actor, "effect_hedge_walk_on_water", dur)
            return true
        end
        core.msg("As you step on solid ground again, the charm fades.", "neutral", actor)
        core.remove_effect(actor, "effect_hedge_walk_on_water")
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_walk_on_water_continuance",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.has_effect(actor, "effect_hedge_walk_on_water")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_effect(actor, "effect_hedge_walk_on_water") then
            hooks.call("xedra:hedge_magic.hedge_walk_on_water_continuance_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_walk_on_water_running_cancel",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil
            and core.has_effect(actor, "effect_hedge_walk_on_water")
            and p.movement_mode == "run"
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_effect(actor, "effect_hedge_walk_on_water") and p.movement_mode == "run" then
            core.remove_effect(actor, "effect_hedge_walk_on_water")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_see_fae_necklace",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.spawn_item(actor, "hedge_see_fae_necklace", 1, true, false, nil)
        end
        return true
    end,
})
