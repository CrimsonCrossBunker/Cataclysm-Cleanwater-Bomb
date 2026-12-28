-- Magiclysm conjuration spells, summoned companions, UPS, and item hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local SUMMONED_UPS_ITEMS = {
    "technomancer_summoned_ups",
    "technomancer_summoned_ups_2",
    "technomancer_summoned_ups_3",
    "technomancer_summoned_ups_4",
    "technomancer_summoned_ups_5",
    "technomancer_summoned_ups_6",
}

local DISPEL_SHARED_ITEMS = {
    "decaying_boneclub", "tentacle_whip", "fleshpouch", "aura_caustic",
    "item_biomancer_scalpel_fingers", "druid_recurve", "druid_naturearrows1",
    "druid_quiver", "druid_quiver_plus", "aura_feral", "aura_feral_plus",
    "druid_bandages", "arrow_druid", "aura_bearmantle", "druid_bramble_spear_item",
    "aura_druid_breathing_water", "aura_druid_waterwalk", "stonefist",
    "aura_stoneskin", "eshaper_hammer", "eshaper_pickaxe", "eshaper_ax",
    "eshaper_knife", "eshaper_shovel", "finger_firelighter", "ice_gliders",
    "shield_ice", "armor_frost", "flamesword", "jar_3l_force", "impactsling",
    "stormhammer", "stormglove", "electric_lighter", "flask_ethereal_rebreather",
    "item_armor_magus_mage_conjured_armor", "magic_lamp",
    "technomancer_summoned_radio", "technomancer_welder",
    "technomancer_far_sight_lens", "thought_shield_item",
}

local DISJUNCTION_EXTRA_ITEMS = {
    "item_kelvinist_frozen_heart", "druid_thorn_skin_item", "bonespear",
    "longsword_holy", "technomancer_summoned_ups", "alchemist_bomb",
    "alchemist_mine", "artificer_toolkit", "demon_possession_aura",
    "aura_auroral_guard", "holy_shield", "longsword_judgement", "flarewhip",
    "force_magical_armor", "subzero_talons", "aura_cold_energy", "pocket_sun",
    "thought_shield_plus_item",
}

local DISPEL_SHARED_TRAITS = {
    "BIO_LASHING_TENTACLES",
    "BIOMANCER_EAT_TONS_OF_FOOD_01",
    "BIOMANCER_EAT_TONS_OF_FOOD_02",
    "BIOMANCER_EAT_TONS_OF_FOOD_03",
    "BIOMANCER_EAT_TONS_OF_FOOD_04",
    "BIOMANCER_EAT_TONS_OF_FOOD_05",
}

local DUST_REBORN_CLEARED_VITAMINS = {
    "bad_food", "blood", "calcium", "instability", "iron", "mutagen",
    "mutagen_alpha", "mutagen_batrachian", "mutagen_beast", "mutagen_bird",
    "mutagen_cattle", "mutagen_cephalopod", "mutagen_chelator", "mutagen_chimera",
    "mutagen_elfa", "mutagen_feline", "mutagen_fish", "mutagen_gastropod",
    "mutagen_human", "mutagen_insect", "mutagen_lizard", "mutagen_lupine",
    "mutagen_medical", "mutagen_mouse", "mutagen_plant", "mutagen_rabbit",
    "mutagen_raptor", "mutagen_rat", "mutagen_slime", "mutagen_spider",
    "mutagen_troglobite", "mutagen_ursine", "mutagenic_slurry",
    "mutant_toxin", "redcells", "vitC",
}

local ZOMBIE_SUMMON_TIERS = {
    { 35, "summon_skeleton_hulk" },
    { 28, "summon_skeleton_brute" },
    { 21, "summon_skeleton" },
    { 14, "summon_zombie_brute" },
    { 7, "summon_tough_zombie" },
    { 0, "summon_zombie" },
}

local ZOMBIE_SWARM_TIERS = {
    { 35, "summon_zougar_hunter" },
    { 30, "summon_dog_zombie_hulk" },
    { 25, "summon_dog_skeleton_brute" },
    { 20, "summon_dog_zombie_brute" },
    { 15, "summon_wolf_skeleton" },
    { 10, "summon_zougar" },
    { 5, "summon_dog_skeleton" },
    { 0, "summon_zombie_dog" },
}

local function clear_conjured_gear(actor, include_disjunction)
    for _, item_id in ipairs(DISPEL_SHARED_ITEMS) do
        MH.remove_item_type(actor, item_id)
    end
    if include_disjunction then
        for _, item_id in ipairs(DISJUNCTION_EXTRA_ITEMS) do
            MH.remove_item_type(actor, item_id)
        end
    end
    for _, trait_id in ipairs(DISPEL_SHARED_TRAITS) do
        MH.lose_trait(actor, trait_id)
    end
end

local function pick_tier_spell(level, tiers)
    for _, entry in ipairs(tiers) do
        if level >= entry[1] then
            return entry[2]
        end
    end
    return nil
end

hooks.define({
    id = "magiclysm:conjuration_items.call_foraging_beetles.can",
    kind = "query",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.call_foraging_beetles",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.cast_spell(p.actor, "mag_summon_mushrooms", { min_level = 5 })
        services.messages.add(services.translate("The beetles come swiftly, bearing some mushrooms."), "good")
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.classless_clean_clothing_and_self_items",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        MH.set_item_flag(p.target_item, "FILTHY", false)
        return true
    end,
})

local function chargeable_carried_items(actor)
    local out = {}
    for _, item in ipairs(MH.carried_items(actor)) do
        if MH.item_is_chargeable(item) then
            local cur, mx = MH.item_battery_stats(item)
            if mx > cur then
                out[#out + 1] = item
            end
        end
    end
    return out
end

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_get_item_count_2",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.set_var(p.actor, "technomancer_conjure_ups_item_count", MH.var_num(p.actor, "technomancer_conjure_ups_item_count") + 1)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_get_item_count",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.set_var(p.actor, "technomancer_conjure_ups_item_count", #chargeable_carried_items(p.actor))
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_ammend_item_count",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local pwr = MH.var_num(p.actor, "technomancer_conjure_ups_powering")
        local cnt = MH.var_num(p.actor, "technomancer_conjure_ups_item_count")
        return pwr >= 1 and cnt >= 1 and (pwr / cnt) < 1
    end,
    run = function(p)
        local pwr = MH.var_num(p.actor, "technomancer_conjure_ups_powering")
        local cnt = MH.var_num(p.actor, "technomancer_conjure_ups_item_count")
        if not (pwr >= 1 and cnt >= 1 and (pwr / cnt) < 1) then
            return false
        end
        MH.set_var(p.actor, "technomancer_conjure_ups_item_count", math.floor(pwr))
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_power_items_distribution",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    when = function(p)
        return MH.var_num(p.actor, "technomancer_conjure_ups_powering") >= 1
    end,
    run = function(p)
        local remaining = MH.var_num(p.actor, "technomancer_conjure_ups_powering")
        if remaining < 1 or not MH.item_is_chargeable(p.target_item) then
            return false
        end
        local cur, mx = MH.item_battery_stats(p.target_item)
        local headroom = math.max(0, mx - cur)
        if headroom < 1 then
            MH.set_var(p.actor, "technomancer_conjure_ups_powering_used", 0)
            return false
        end
        local cap = MH.var_num(p.actor, "technomancer_conjure_ups_max_indv_power")
        local used = (cap >= 1) and math.min(headroom, cap) or math.min(headroom, remaining)
        used = math.floor(math.min(used, remaining))
        if used < 1 then
            MH.set_var(p.actor, "technomancer_conjure_ups_powering_used", 0)
            return false
        end
        local applied = math.max(0, MH.modify_item_battery(p.target_item, used))
        MH.set_var(p.actor, "technomancer_conjure_ups_powering_used", applied)
        MH.set_var(p.actor, "technomancer_conjure_ups_powering", math.max(0, remaining - applied))
        return applied > 0
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_power_items",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.var_num(p.actor, "technomancer_conjure_ups_powering") >= 1
            and MH.var_num(p.actor, "technomancer_conjure_ups_item_count") >= 1
    end,
    run = function(p)
        if not (MH.var_num(p.actor, "technomancer_conjure_ups_powering") >= 1
            and MH.var_num(p.actor, "technomancer_conjure_ups_item_count") >= 1) then
            return false
        end
        for _, item in ipairs(chargeable_carried_items(p.actor)) do
            if MH.var_num(p.actor, "technomancer_conjure_ups_powering") < 1 then
                break
            end
            hooks.call("magiclysm:conjuration_items.conjure_ups_effect_power_items_distribution", {
                actor = p.actor,
                target_item = item,
            })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.var_num(p.actor, "technomancer_conjure_ups_powering") >= 1
    end,
    run = function(p)
        for _ = 1, 64 do
            local remaining = MH.var_num(p.actor, "technomancer_conjure_ups_powering")
            if remaining < 1 then
                break
            end
            local targets = chargeable_carried_items(p.actor)
            local cnt = #targets
            MH.set_var(p.actor, "technomancer_conjure_ups_item_count", cnt)
            if cnt < 1 then
                break
            end
            if (remaining / cnt) < 1 then
                cnt = math.floor(remaining)
                MH.set_var(p.actor, "technomancer_conjure_ups_item_count", cnt)
                if cnt < 1 then
                    break
                end
            end
            MH.set_var(p.actor, "technomancer_conjure_ups_max_indv_power", math.floor(remaining / cnt))
            local before_remaining = remaining
            for _, item in ipairs(targets) do
                if MH.var_num(p.actor, "technomancer_conjure_ups_powering") < 1 then
                    break
                end
                hooks.call("magiclysm:conjuration_items.conjure_ups_effect_power_items_distribution", {
                    actor = p.actor,
                    target_item = item,
                })
            end
            if MH.var_num(p.actor, "technomancer_conjure_ups_powering") >= before_remaining then
                break
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_effect_begin",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_item(p.actor, "technomancer_summoned_ups")
    end,
    run = function(p)
        if not MH.has_item(p.actor, "technomancer_summoned_ups") then
            return false
        end
        hooks.schedule(60, "magiclysm:conjuration_items.conjure_ups_effect_begin", { actor = p.actor }, p.actor and {
            scope = "character",
            actor = p.actor,
        } or nil)
        MH.set_var(p.actor, "technomancer_conjure_ups_powering", (MH.spell_level(p.actor, "technomancer_conjure_ups") / 3) + 1)
        hooks.call("magiclysm:conjuration_items.conjure_ups_effect", { actor = p.actor })
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_remover",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        for _, item_id in ipairs(SUMMONED_UPS_ITEMS) do
            MH.remove_item_type(p.actor, item_id)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.conjure_ups_initiate",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local mod = MH.jm_proficiency_modifier(p.actor, "prof_magic_summon")
        local dur = math.floor(((MH.spell_level(p.actor, "technomancer_conjure_ups") * 100) + 1000) * mod)
        hooks.schedule(dur, "magiclysm:conjuration_items.conjure_ups_remover", { actor = p.actor }, p.actor and {
            scope = "character",
            actor = p.actor,
        } or nil)
        MH.spawn_item(p.actor, "technomancer_summoned_ups", 1)
        hooks.call("magiclysm:conjuration_items.conjure_ups_effect_begin", { actor = p.actor })
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.disjunction_remove_items",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    when = function(p)
        return p.effect == "effect_disjunction"
    end,
    run = function(p)
        if p.effect == "effect_disjunction" then
            clear_conjured_gear(p.actor, true)
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.dispel_magic_remove_items",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    when = function(p)
        return p.effect == "effect_dispel_magic"
    end,
    run = function(p)
        if p.effect == "effect_dispel_magic" then
            clear_conjured_gear(p.actor, false)
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.dust_reborn_2",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "DUST_REBORN")
    end,
    run = function(p)
        if not MH.has_trait(p.actor, "DUST_REBORN") then
            return false
        end
        MH.teleport(p.actor, MH.var_tripoint(p.actor, "dust_reborn_teleport"))
        MH.lose_trait(p.actor, "DUST_REBORN")
        if p.actor then
            services.characters.adjust(p.actor, { pain = -math.floor(MH.char_pain(p.actor)) })
        end
        MH.set_char_val_extra(p.actor, "thirst", 0, "=")
        MH.set_char_val_extra(p.actor, "rad", 0, "=")
        for _, vid in ipairs(DUST_REBORN_CLEARED_VITAMINS) do
            MH.adjust_vitamin(p.actor, vid, 0, "=")
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.dust_reborn",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "DUST_REBORN")
    end,
    run = function(p)
        if not MH.has_trait(p.actor, "DUST_REBORN") then
            return { prevent_death = false }
        end
        MH.add_effect(p.actor, "incorporeal", 1)
        MH.add_effect(p.actor, "downed", 1)
        if p.actor then
            services.characters.set_hp_group(p.actor, "ALL", 999)
        end
        MH.adjust_calories(p.actor, 70000, "=", false)
        MH.spawn_item(p.actor, "corpse_painful", 1)
        hooks.schedule(1, "magiclysm:conjuration_items.dust_reborn_2", { actor = p.actor }, p.actor and {
            scope = "character",
            actor = p.actor,
        } or nil)
        services.messages.add(
            services.translate("You feel an insane pain, as your soul is pulled off, out of your body.  Second later, your mind were pulled somewhere else, in the place you visit before."),
            "neutral"
        )
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.lose_stag_beetle_bond",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.lose_trait(p.actor, "MAG_STAG_BEETLE_BOND")
        services.messages.add(
            services.translate("Your bond with the stag beetle fades.  Another can answer the call now."),
            "good"
        )
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.summon_mushrooms",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.cast_spell(p.actor, "mag_summon_mushrooms", { min_level = 1 })
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.summon_stag_beetle",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.cast_spell(p.actor, "mag_call_stag_beetle_real", { targeted = true, min_level = 1 })
        services.messages.add(
            services.translate("The stag beetle arrives, it is massive and powerful.  It can be used to carry you and your belongings so long as you have a wildwood rune and the skill to ride it."),
            "good"
        )
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.call_stag_beetle.can",
    kind = "query",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.call_stag_beetle",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.grant_mutation(p.actor, "MAG_STAG_BEETLE_BOND")
        MH.activate_mutation(p.actor, "MAG_STAG_BEETLE_BOND")
        services.messages.add(
            services.translate("The wildwood beetle makes its call.  You feel something large coming, and it is coming fast."),
            "good"
        )
        local opts = p.actor and { scope = "character", actor = p.actor } or nil
        hooks.schedule(MH.rand_int(5, 50), "magiclysm:conjuration_items.summon_stag_beetle", { actor = p.actor }, opts)
        hooks.schedule(28800, "magiclysm:conjuration_items.lose_stag_beetle_bond", { actor = p.actor }, opts)
        hooks.schedule(MH.rand_int(25, 50), "magiclysm:conjuration_items.summon_mushrooms", { actor = p.actor }, opts)
        services.messages.add(
            services.translate("The wildwood beetle makes its call, but only some small beetles respond.  They'll bring you a small gift."),
            "good"
        )
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.stag_beetle_selector",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local choices = {}
        local targets = {}
        if hooks.query("magiclysm:conjuration_items.call_stag_beetle.can", { actor = p.actor }) then
            choices[#choices + 1] = {
                id = "stag",
                label = services.translate("Call stag beetle for riding"),
                description = services.translate("Call a stag beetle for riding.  Will respond if you haven't called for one in awhile."),
                hotkey = "1",
                enabled = true,
            }
            targets.stag = "magiclysm:conjuration_items.call_stag_beetle"
        end
        if hooks.query("magiclysm:conjuration_items.call_foraging_beetles.can", { actor = p.actor }) then
            choices[#choices + 1] = {
                id = "forage",
                label = services.translate("Call beetles for foraging"),
                description = services.translate("Call local beetles to forage hidden areas around you."),
                hotkey = "2",
                enabled = true,
            }
            targets.forage = "magiclysm:conjuration_items.call_foraging_beetles"
        end
        if #choices > 0 then
            local res = services.interaction.choose(choices, {
                title = services.translate("Select an option"),
                allow_cancel = false,
            })
            if res and res.accepted and res.id and targets[res.id] then
                hooks.call(targets[res.id], { actor = p.actor })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.summon_zombie",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local sid = pick_tier_spell(MH.spell_level(p.actor, "summon_undead"), ZOMBIE_SUMMON_TIERS)
        if sid then
            MH.cast_spell(p.actor, sid)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.summon_zombie_swarm",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local sid = pick_tier_spell(MH.spell_level(p.actor, "summon_undead_swarm"), ZOMBIE_SWARM_TIERS)
        if sid then
            MH.cast_spell(p.actor, sid)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.magus_diamond_imbuement_item",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        MH.set_item_flag(p.target_item, "DIAMOND", true)
        MH.set_item_flag(p.target_item, "DURABLE_MELEE", true)
        MH.set_item_flag(p.target_item, "NO_REPAIR", true)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.magus_far_hand_pull_item.can",
    kind = "query",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.magus_far_hand_pull_item",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.cast_spell(p.actor, "magus_far_hand_pull_items", { targeted = true })
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.technomancer_power_linkage_item",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        MH.set_item_flag(p.target_item, "USE_UPS", true)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.warg_food_isnt_real",
    kind = "action",
    params = { actor = "character?", target = "creature?" },
    when = function(p)
        return not MH.has_trait(p.actor, "THRESH_SPECIES_GOBLIN") and MH.has_item(p.actor, "warg_food")
    end,
    run = function(p)
        if not MH.has_trait(p.actor, "THRESH_SPECIES_GOBLIN") and MH.has_item(p.actor, "warg_food") then
            MH.remove_item_type(p.actor, "warg_food")
            if p.target and p.target ~= p.actor then
                MH.remove_item_type(p.target, "warg_food")
            end
            MH.spawn_item(p.actor, "meat", 1)
            return true
        end
        return false
    end,
})
