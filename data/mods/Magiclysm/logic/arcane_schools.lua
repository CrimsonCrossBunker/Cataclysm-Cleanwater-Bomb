-- Magiclysm arcane schools, attunements, school spells, and mana hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local SPELL_SCHOOL_SET = {}
for _, name in ipairs({
    "NONE", "ANIMIST", "BIOMANCER", "DRUID", "EARTHSHAPER", "KELVINIST", "MAGUS",
    "STORMSHAPER", "TECHNOMANCER", "ALCHEMIST", "ARTIFICER", "BIOTEK", "BLOOD_MAGE",
    "BOREAL_MAGE", "CLEANSING_FLAME", "CRUSADER", "EARTH_ELEMENTAL", "FIRE_ELEMENTAL",
    "FORCE_MAGE", "GAIAS_CHOSEN", "GOLEMANCER", "GLACIER_MAGE", "GRAVITY_MAGE",
    "ICE_ELEMENTAL", "ILLUSIONIST", "MAGNETISM_MAGE", "OVERCLOCKER", "PERMAFROST_MAGE",
    "RADIATION_MAGE", "SHAMAN", "SHAPESHIFTER", "SOULFIRE", "STORM_ELEMENTAL",
    "STORMCALLER", "SUN_MAGE", "TUNDRA_MAGE", "VOID_MAGE", "VULCANIST", "WITHER_MAGE",
}) do
    SPELL_SCHOOL_SET[name] = true
end

local PORTAL_STORMS = {
    distant_portal_storm = true,
    portal_storm = true,
    close_portal_storm = true,
}

local function define_attunement_gift(hook_id, trait_id, var_key, grant_trait, deact_key)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            if not p.actor then
                return false
            end
            if not MH.has_trait(p.actor, trait_id) then
                services.variables.set(p.actor, deact_key, 1)
                return false
            end
            if MH.var_str(p.actor, var_key) == "yes" then
                return false
            end
            MH.grant_mutation(p.actor, grant_trait)
            MH.set_var(p.actor, var_key, "yes")
            return true
        end,
    })
end

local function define_mana_upgrade(outer_id, part2_id, spell_id, trait_id, check_day, min_z)
    local function can_cast(actor)
        return (check_day and not MH.is_night() or not check_day and MH.is_night())
            and MH.creature_z(actor) >= min_z
    end
    hooks.define({
        id = part2_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            local roll = services.random.native_int(1, 10)
            local bonus = MH.spell_level(p.actor, spell_id) + (MH.char_skill(p.actor, "spellcraft") / 2)
            if (roll + bonus) > 15 then
                MH.mutate_towards(p.actor, trait_id, "MANATOUCHED", false)
                return true
            end
            services.messages.add(
                services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice."),
                "neutral"
            )
            return false
        end,
    })
    hooks.define({
        id = outer_id,
        kind = "action",
        params = { actor = "character?", spell_level = "number?", target = "creature?" },
        run = function(p)
            if can_cast(p.actor) then
                hooks.call(part2_id, { actor = p.actor })
                return true
            end
            services.messages.add(
                services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect."),
                "neutral"
            )
            return false
        end,
    })
end

local function push_nearby_enemies_back(victim, caster, power_level)
    if not victim then
        return false
    end
    local caster_pos = MH.creature_pos(caster)
    local weight_mg = MH.creature_weight_mg(victim)
    local ratio = (weight_mg > 0) and ((power_level * 55 + 27.5) / (weight_mg / 1000000)) or 20
    local shove = MH.clamp((ratio - 1) * 1.5, 0, 20)
    if services.random.native_probability(ratio * 1000, 1000) then
        MH.add_effect(victim, "downed", 2)
    end
    if not MH.is_monster(victim) then
        pcall(services.characters.knockback, victim, {
            force = math.floor(shove),
            stun = 2,
            dam_mult = math.floor(1 + (shove * 0.4)),
            direction = caster_pos,
        })
    end
    return true
end

local function choose_carried_item_for(actor, filter_fn, target_hook)
    if not actor then
        return false
    end
    local candidates = {}
    for _, item in ipairs(MH.carried_items(actor)) do
        if not filter_fn or filter_fn(item) then
            candidates[#candidates + 1] = item
        end
    end
    if #candidates == 0 then
        return false
    end
    local r = services.inventory.choose(actor, candidates)
    if r and r.ok and r.value and r.value.item then
        hooks.call(target_hook, { actor = actor, target_item = r.value.item })
        return true
    end
    return false
end

hooks.define({
    id = "magiclysm:arcane_schools.attunement_artificer_battery_recharging_charger",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    when = function(p)
        local cur, mx = MH.item_battery_stats(p.target_item)
        return cur < mx
    end,
    run = function(p)
        local cur, mx = MH.item_battery_stats(p.target_item)
        if cur >= mx then
            return false
        end
        local delta = MH.spell_level(p.actor, "spy_wasp") + MH.spell_level(p.actor, "artificer_toolkit")
        MH.modify_item_battery(p.target_item, delta)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.attunement_artificer_battery_recharging",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_trait(p.actor, "ARTIFICER") then
            services.variables.set(p.actor, "eoc_deact:EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING", 1)
            return false
        end
        for _, item in ipairs(MH.carried_items(p.actor)) do
            local cur, mx = MH.item_battery_stats(item)
            if cur < mx then
                hooks.call("magiclysm:arcane_schools.attunement_artificer_battery_recharging_charger", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_cleanup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.remove_effect(p.actor, "effect_flame_immunity")
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_3",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if MH.char_mana(p.actor, "current") >= 1 then
            MH.add_mana_raw(p.actor, -1)
            MH.add_effect(p.actor, "effect_flame_immunity", 2)
            local pos = MH.creature_pos(p.actor)
            if pos and MH.safe_id("field", "fd_fire") then
                services.gameplay.environment.add_field_area(pos, "fd_fire", { radius = 0, intensity = 1 })
            end
            hooks.schedule(1, "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_2", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
            return true
        end
        services.messages.add(
            services.translate("You do not have enough mana to fuel your searing footsteps!"),
            "bad"
        )
        MH.remove_effect(p.actor, "effect_burning_trail")
        hooks.schedule(2, "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_cleanup", { actor = p.actor }, p.actor and {
            scope = "character",
            actor = p.actor,
        } or nil)
        return false
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_2",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_burning_trail")
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_burning_trail") then
            return hooks.call("magiclysm:arcane_schools.cleansing_flame_fire_foosteps_3", { actor = p.actor })
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.cleansing_flame_fire_foosteps",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local opts = p.actor and { scope = "character", actor = p.actor } or nil
        if not MH.has_effect(p.actor, "effect_burning_trail") then
            MH.add_effect(p.actor, "effect_burning_trail", -1)
            MH.add_effect(p.actor, "effect_flame_immunity", 2)
            hooks.schedule(1, "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_2", { actor = p.actor }, opts)
            return true
        end
        MH.remove_effect(p.actor, "effect_burning_trail")
        hooks.schedule(2, "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_cleanup", { actor = p.actor }, opts)
        return false
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.feral_dabble_spells_selector_spell",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    run = function(p)
        local caster = p.caster or p.target or p.actor
        MH.set_var(caster, "feral_dabbler_chosen_spell_number", services.random.native_int(0, 99) + 1)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.feral_magus_push_nearby_enemies_back",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        return push_nearby_enemies_back(p.actor, p.caster or p.target or p.actor, 8)
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_push_nearby_enemies_back",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        local caster = p.caster or p.target or p.actor
        return push_nearby_enemies_back(p.actor, caster, MH.spell_level(caster, "magus_push_nearby_enemies_back"))
    end,
})

define_attunement_gift("magiclysm:arcane_schools.give_clairvoyance_off", "RADIATION_MAGE", "attunement_attunement_u_got_radiation_mage_attunement", "CLAIRVOYANCE_OFF", "eoc_deact:EOC_GIVE_CLAIRVOYANCE_OFF")

define_attunement_gift("magiclysm:arcane_schools.give_freezing_aura_off", "TUNDRA_MAGE", "attunement_attunement_u_got_tundra_mage_attunement", "FREEZING_AURA_OFF", "eoc_deact:EOC_GIVE_FREEZING_AURA_OFF")

define_attunement_gift("magiclysm:arcane_schools.give_frozen_pressure_off", "GLACIER_MAGE", "attunement_attunement_u_got_glacier_mage_attunement", "FROZEN_PRESSURE_OFF", "eoc_deact:EOC_GIVE_FROZEN_PRESSURE_OFF")

define_attunement_gift("magiclysm:arcane_schools.give_mind_read", "SHAMAN", "attunement_attunement_u_got_shaman_attunement", "MIND_READ_OFF", "eoc_deact:EOC_GIVE_MIND_READ")

define_attunement_gift("magiclysm:arcane_schools.give_soul_pressure_off", "SOULFIRE", "attunement_attunement_u_got_soulfire_attunement", "SOUL_PRESSURE_OFF", "eoc_deact:EOC_GIVE_SOUL_PRESSURE_OFF")

define_attunement_gift("magiclysm:arcane_schools.give_toxic_aura_off", "WITHER_MAGE", "attunement_attunement_u_got_wither_mage_attunement", "TOXIC_AURA_OFF", "eoc_deact:EOC_GIVE_TOXIC_AURA_OFF")

hooks.define({
    id = "magiclysm:arcane_schools.kelvinist_heat_food_spell_item",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        MH.set_item_flag(p.target_item, "HOT", true)
        MH.set_item_flag(p.target_item, "FROZEN", false)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.kelvinist_heat_food_spell",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        choose_carried_item_for(p.actor, function(item)
            local ir = services.items.snapshot(item)
            local cat = ir and ir.ok and ir.value and ir.value.category and ir.value.category.id or nil
            return cat == "food" or cat == "drink"
        end, "magiclysm:arcane_schools.kelvinist_heat_food_spell_item")
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.kelvinist_set_everyone_on_fire",
    kind = "action",
    params = { actor = "creature?", caster = "creature?", target = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        if not p.actor then
            return false
        end
        local caster = p.caster or p.target or p.actor
        local lvl = MH.spell_level(caster, "kelvinist_set_everyone_on_fire")
        MH.set_var(p.actor, "kelvinist_explosion_level", lvl)
        MH.cast_spell(p.actor, "kelvinist_set_everyone_on_fire_secondary", {
            hit_self = true,
            min_level = math.floor(MH.var_num(p.actor, "kelvinist_explosion_level")),
        })
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_diamond_imbuement",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        choose_carried_item_for(p.actor, function(item)
            local ir = services.items.snapshot(item)
            local cat = ir and ir.ok and ir.value and ir.value.category and ir.value.category.id or nil
            return cat == "weapons"
        end, "magiclysm:conjuration_items.magus_diamond_imbuement_item")
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_far_hand_pull_creature.can",
    kind = "query",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_far_hand_pull_creature",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.cast_spell(p.actor, "magus_far_hand_pull_creatures", { targeted = true })
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_far_hand_pull",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local choices = {}
        local targets = {}
        if hooks.query("magiclysm:conjuration_items.magus_far_hand_pull_item.can", { actor = p.actor }) then
            choices[#choices + 1] = {
                id = "pull_item",
                label = services.translate("Grab Item"),
                description = services.translate("Pick up an item and pull it to you"),
                hotkey = "a",
                enabled = true,
            }
            targets.pull_item = "magiclysm:conjuration_items.magus_far_hand_pull_item"
        end
        if hooks.query("magiclysm:arcane_schools.magus_far_hand_pull_creature.can", { actor = p.actor }) then
            choices[#choices + 1] = {
                id = "pull_creature",
                label = services.translate("Pull Creature"),
                description = services.translate("Target a creature and pull it toward you"),
                hotkey = "b",
                enabled = true,
            }
            targets.pull_creature = "magiclysm:arcane_schools.magus_far_hand_pull_creature"
        end
        if #choices > 0 then
            local res = services.interaction.choose(choices, {
                title = services.translate("Select an option"),
                allow_cancel = true,
            })
            if res and res.accepted and res.id and targets[res.id] then
                hooks.call(targets[res.id], { actor = p.actor })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_mark",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local pos = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        if pos then
            MH.set_var(p.actor, "magus_teleport_mark", pos)
        end
        services.messages.add(
            services.translate("As you make the gestures and recite the incantation, a brief glow fills your surroundings."),
            "good"
        )
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_recall",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        services.messages.add(
            services.translate("You shout out the word of recall and suddenly you are somewhere else."),
            "good"
        )
        MH.teleport(p.actor, MH.var_tripoint(p.actor, "magus_teleport_mark"))
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_stop_attack_shield",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_magus_mageshield")
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_magus_mageshield") then
            MH.remove_effect(p.actor, "effect_magus_mageshield")
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_flash_spellcasting_finish",
    kind = "action",
    params = { actor = "character?", difficulty = "number?", school = "string?" },
    when = function(p)
        return SPELL_SCHOOL_SET[p.school or ""] == true and MH.has_trait(p.actor, "MANA_LUM_FLASH")
    end,
    run = function(p)
        if not (SPELL_SCHOOL_SET[p.school or ""] == true and MH.has_trait(p.actor, "MANA_LUM_FLASH")) then
            return
        end
        if services.random.native_probability(1, 100) then
            local dur = (5 * (p.difficulty or 0)) * services.random.native_float(0.5, 2)
            MH.add_effect(p.actor, "effect_manatouched_mana_flash_active", dur)
            services.messages.add(services.translate("Your ley lines flare up!"), "mixed")
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_lum_external_random_trigger",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_trait(p.actor, "MANA_LUM_EXTERNAL") then
            services.variables.set(p.actor, "eoc_deact:EOC_MANA_LUM_EXTERNAL_RANDOM_TRIGGER", 1)
            return false
        end
        local max_m = MH.char_mana(p.actor, "maximum") * 0.75
        if max_m > 0 and services.random.native_probability(MH.char_mana(p.actor, "current"), max_m) then
            MH.add_effect(p.actor, "effect_manatouched_external_mana_luminance", MH.rand_int(300, 900))
            services.messages.add(services.translate("The air around you suddenly shimmers with a lambent glow."), "mixed")
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_lum_external_spellcasting_finish",
    kind = "action",
    params = { actor = "character?", school = "string?" },
    when = function(p)
        return SPELL_SCHOOL_SET[p.school or ""] == true and MH.has_trait(p.actor, "MANA_LUM_EXTERNAL")
    end,
    run = function(p)
        if not (SPELL_SCHOOL_SET[p.school or ""] == true and MH.has_trait(p.actor, "MANA_LUM_EXTERNAL")) then
            return
        end
        local max_m = MH.char_mana(p.actor, "maximum") * 15
        if max_m > 0 and services.random.native_probability(MH.char_mana(p.actor, "current"), max_m) then
            MH.add_effect(p.actor, "effect_manatouched_external_mana_luminance", MH.rand_int(300, 900))
            services.messages.add(services.translate("The air around you suddenly shimmers with a lambent glow."), "mixed")
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_leech_player_not_worn",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local actor = p.actor or services.characters.avatar()
        return not MH.is_wearing(actor, "mana_leech_shackle") and MH.has_item(actor, "mana_leech_shackle")
    end,
    run = function(p)
        local actor = p.actor or services.characters.avatar()
        if not MH.is_wearing(actor, "mana_leech_shackle") and MH.has_item(actor, "mana_leech_shackle") then
            MH.remove_item_type(actor, "mana_leech_shackle")
            MH.spawn_item(actor, "mana_leech_shackle_unlocked", 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_leech_start",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "WEARING_MANA_LEECH")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "WEARING_MANA_LEECH") then
            MH.cast_spell(p.actor, "gain_mana_leech_shackle")
            MH.lose_trait(p.actor, "WEARING_MANA_LEECH")
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_leech_unlock",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.is_wearing(p.actor, "mana_leech_shackle") then
            MH.consume_item(p.actor, "mana_leech_unlock_scroll", 1, 0)
            MH.remove_item_type(p.actor, "mana_leech_shackle")
            MH.cast_spell(p.actor, "gain_mana_leech_shackle_unlocked")
            services.messages.add(
                services.translate("As you complete the incantation, your mana-leech shackle becomes loose and inert.  It won't stop you from casting spells anymore."),
                "good"
            )
            return true
        end
        services.messages.add(
            services.translate("You are not wearing a mana-leech shackle, so this spell wouldn't do anything for you."),
            "info"
        )
        return false
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.perk_portal_storm_mana_mutator",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_trait(p.actor, "perk_portal_storm_mutator_mana") then
            services.variables.set(p.actor, "eoc_deact:EOC_PERK_PORTAL_STORM_MANA_MUTATOR", 1)
            return false
        end
        if not (PORTAL_STORMS[MH.weather_id() or ""] == true
            and MH.is_outside(p.actor)
            and transition.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", { actor = p.actor })) then
            return false
        end
        if not services.random.native_probability(1, 3) then
            return false
        end
        services.messages.add(services.translate("Your whole body pulses in time with the raging storm."), "info")
        MH.adjust_vitamin(p.actor, "mutagen_manatouched", 2500, "+=")
        MH.adjust_vitamin(p.actor, "mutagen", 1000, "+=")
        if p.actor then
            services.mutations.mutate(p.actor, 0, true)
        end
        MH.adjust_vitamin(p.actor, "mutagen_manatouched", 2500, "-=")
        MH.adjust_vitamin(p.actor, "mutagen", 1000, "-=")
        return true
    end,
})

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_add1", "magiclysm:arcane_schools.spell_grant_mana_add1_part2", "mana_upgrade_efficiency_01", "MANA_ADD1", true, 1)

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_add2", "magiclysm:arcane_schools.spell_grant_mana_add2_part2", "mana_upgrade_efficiency_02", "MANA_ADD2", false, 1)

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_mult1", "magiclysm:arcane_schools.spell_grant_mana_mult1_part2", "mana_upgrade_sensitivity_01", "MANA_MULT1", true, 1)

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_mult2", "magiclysm:arcane_schools.spell_grant_mana_mult2_part2", "mana_upgrade_sensitivity_02", "MANA_MULT2", false, 1)

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_regen1", "magiclysm:arcane_schools.spell_grant_mana_regen1_part2", "mana_upgrade_regeneration_01", "MANA_REGEN1", true, 1)

define_mana_upgrade("magiclysm:arcane_schools.spell_grant_mana_regen2", "magiclysm:arcane_schools.spell_grant_mana_regen2_part2", "mana_upgrade_regeneration_02", "MANA_REGEN2", false, 1)

hooks.define({
    id = "magiclysm:arcane_schools.technomancer_power_linkage",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        choose_carried_item_for(p.actor, nil, "magiclysm:conjuration_items.technomancer_power_linkage_item")
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.thaumic_zombie_mana_drain",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if not p.target then
            return false
        end
        MH.add_mana_raw(p.target, -5)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.thaumic_zombie_mana_drain_bite",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if not p.target then
            return false
        end
        MH.add_mana_raw(p.target, -15)
        return true
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.crystal_spawn",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.has_trait(p.actor, "MANA_CRYST_MANA") then
            MH.cast_spell(p.actor, "crystallize_mana_crystal_5")
            return true
        end
        MH.cast_spell(p.actor, "crystallize_mana_1")
        return false
    end,
})
