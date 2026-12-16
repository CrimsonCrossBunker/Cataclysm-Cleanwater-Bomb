-- Magiclysm shapeshifting, wildshape cloaks, fantasy species, and armor subsume hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local FANTASY_BUILDS = {
    "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD",
    "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD",
}

local FANTASY_SPECIES_THRESHOLDS = {
    "THRESH_SPECIES_ELF", "THRESH_SPECIES_DWARF", "THRESH_SPECIES_GOBLIN",
    "THRESH_SPECIES_LIZARDFOLK", "THRESH_SPECIES_RAVENFOLK",
}

local PURIFIER_MUTAGEN_MAP = {
    { "ELVEN_BUILD", "mutagen_species_elf" },
    { "DWARVEN_BUILD", "mutagen_species_dwarf" },
    { "GOBLIN_BUILD", "mutagen_species_goblin" },
    { "LIZARDFOLK_BUILD", "mutagen_species_lizardfolk" },
    { "RAVENFOLK_BUILD", "mutagen_species_ravenfolk" },
}

local LARGE_SHIFT_FACTORS = { 12, 6, 2, 1.5, nil }
local BEAR_CLOAK_FACTORS = { 12, 6, 2, 1.5, nil }
local DEER_CLOAK_IN_FACTORS = { { 4, "/=" }, { 2, "/=" }, nil, { 1.5, "*=" }, { 3, "*=" } }
local DEER_CLOAK_OUT_FACTORS = { { 4, "*=" }, { 2, "*=" }, nil, { 1.5, "/=" }, { 3, "/=" } }
local FISH_CLOAK_FACTORS = { nil, 2, 4, 6, 10 }

local ELF_WILDERNESS_TERRAINS = {
    t_barkfloor = true, t_barkfloor_noroof = true, t_heartwood_floor = true,
    t_floor_primitive = true, t_dirtfloor_thatchroof = true, t_dirtfloor = true,
    t_dirtfloor_no_roof = true,
}

local ELVENKIND_TERRAINS = {
    t_tree_young = true, t_bamboo_tall = true, t_grass_long = true,
}

local ARMOR_SUBSUME_FLAGS = {
    "SHAPESHIFTED_ARMOR", "SEMITANGIBLE", "UNRESTRICTED", "INTANGIBLE_ARMOR", "UNBREAKABLE",
}

local function cloak_of_elvenkind_active(actor)
    if not (MH.is_outside(actor) and MH.has_effect(actor, "effect_elven_cloak_effect")) then
        return false
    end
    local tid = MH.char_terrain_id(actor)
    return MH.char_terrain_has_flag(actor, "SHRUB")
        or ELVENKIND_TERRAINS[tid or ""] == true
        or MH.char_at_om_location(actor, "forest")
        or MH.char_at_om_location(actor, "forest_thick")
end

local function is_elf_wilderness_equivalent(actor)
    local tid = MH.char_terrain_id(actor)
    return ELF_WILDERNESS_TERRAINS[tid or ""] == true
        or MH.char_on_furniture(actor, "f_large_groundsheet")
        or MH.char_on_furniture(actor, "f_fema_groundsheet")
        or MH.char_on_furniture(actor, "f_center_groundsheet")
        or MH.char_at_om_location(actor, "park")
        or MH.char_at_om_location(actor, "park_5")
        or MH.char_at_om_location(actor, "park_7")
end

local function apply_mixed_size_calories(actor, size_idx, table_by_size)
    local spec = table_by_size[size_idx]
    if spec then
        MH.adjust_calories(actor, spec[1], spec[2], false)
    end
end

local function define_wildshape_cloak(wear_id, remove_id, item_id, on_wear, on_remove)
    hooks.define({
        id = wear_id,
        kind = "action",
        params = { actor = "character?", itype = "string?" },
        when = function(p)
            return p.itype == item_id and not MH.char_has_flag(p.actor, "TEMPORARY_SHAPESHIFT")
        end,
        run = function(p)
            if p.itype == item_id and not MH.char_has_flag(p.actor, "TEMPORARY_SHAPESHIFT") then
                local size_idx = MH.char_val_extra(p.actor, "size")
                MH.set_var(p.actor, "preshift_size", size_idx)
                on_wear(p.actor, size_idx)
            end
        end,
    })
    hooks.define({
        id = remove_id,
        kind = "action",
        params = { actor = "character?", itype = "string?" },
        when = function(p)
            return p.itype == item_id
        end,
        run = function(p)
            if p.itype == item_id then
                on_remove(p.actor, MH.var_num(p.actor, "preshift_size"))
            end
        end,
    })
end

hooks.define({
    id = "magiclysm:encounters_perks.cloak_of_elvenkind_turn_off",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "FOREST_STEALTH") and not cloak_of_elvenkind_active(p.actor)
    end,
    run = function(p)
        if MH.has_trait(p.actor, "FOREST_STEALTH") and not cloak_of_elvenkind_active(p.actor) then
            MH.lose_trait(p.actor, "FOREST_STEALTH")
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.cloak_of_elvenkind_turn_on",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return not MH.has_trait(p.actor, "FOREST_STEALTH") and cloak_of_elvenkind_active(p.actor)
    end,
    run = function(p)
        if not MH.has_trait(p.actor, "FOREST_STEALTH") and cloak_of_elvenkind_active(p.actor) then
            MH.grant_mutation(p.actor, "FOREST_STEALTH")
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter_2",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not MH.char_near_om_loc(p.actor, "road", 3) then
            MH.set_var(p.actor, "magiclysm_elf_is_in_wilderness", 1)
            return true
        end
        MH.set_var(p.actor, "magiclysm_elf_is_in_wilderness", 0)
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "ELVEN_NEED_FOR_WILDERNESS")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "ELVEN_NEED_FOR_WILDERNESS") then
            hooks.call("magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter_2", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.elf_wilderness_equivalents",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return is_elf_wilderness_equivalent(p.actor)
    end,
    run = function(p)
        return is_elf_wilderness_equivalent(p.actor)
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.demon_possession_remove",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        services.messages.add(services.translate("Your body shrinks and warps as your size decreases!"), "bad")
        MH.apply_size_calories(p.actor, MH.var_num(p.actor, "preshift_size"), LARGE_SHIFT_FACTORS, "/=")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.demon_possession",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local opts = p.actor and { scope = "character", actor = p.actor } or nil
        local delay = math.floor((MH.spell_level(p.actor, "demonic_possession") * 309) + 3600)
        if not MH.has_trait(p.actor, "HUGE") and not MH.has_trait(p.actor, "HUGE_OK") then
            services.messages.add(services.translate("Your body swells and warps as your size increases!"), "good")
            local size_idx = MH.char_val_extra(p.actor, "size")
            MH.set_var(p.actor, "preshift_size", size_idx)
            MH.apply_size_calories(p.actor, size_idx, LARGE_SHIFT_FACTORS, "*=")
            MH.cast_spell(p.actor, "demonic_possession_real")
            hooks.schedule(delay, "magiclysm:encounters_perks.demon_possession_remove", { actor = p.actor }, opts)
            return true
        end
        services.messages.add(services.translate("Your body fills with demonic power!"), "good")
        MH.cast_spell(p.actor, "demonic_possession_real")
        hooks.schedule(delay, "magiclysm:encounters_perks.demon_possession_remove", { actor = p.actor }, opts)
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.giant_growth_mutation_remove",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "BIO_GIANT_GROWTH")
    end,
    run = function(p)
        if not MH.has_trait(p.actor, "BIO_GIANT_GROWTH") then
            return false
        end
        services.messages.add(services.translate("Your body shrinks and warps as your size decreases!"), "bad")
        MH.apply_size_calories(p.actor, MH.var_num(p.actor, "preshift_size"), LARGE_SHIFT_FACTORS, "/=")
        MH.lose_trait(p.actor, "BIO_GIANT_GROWTH")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.giant_growth_mutation",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not MH.has_trait(p.actor, "HUGE")
            and not MH.has_trait(p.actor, "HUGE_OK")
            and not MH.has_trait(p.actor, "BIO_GIANT_GROWTH") then
            services.messages.add(services.translate("Your body swells and warps as your size increases!"), "good")
            local size_idx = MH.char_val_extra(p.actor, "size")
            MH.set_var(p.actor, "preshift_size", size_idx)
            MH.apply_size_calories(p.actor, size_idx, LARGE_SHIFT_FACTORS, "*=")
            MH.grant_mutation(p.actor, "BIO_GIANT_GROWTH")
            local dur = math.floor(((MH.spell_level(p.actor, "biomancer_giant_growth") * 40) + 300)
                * MH.jm_proficiency_modifier(p.actor, "prof_magic_transformation"))
            hooks.schedule(dur, "magiclysm:encounters_perks.giant_growth_mutation_remove", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
            return true
        end
        services.messages.add(services.translate("You are already enormous--the spell cannot make you any larger!"), "neutral")
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.lose_cloak_of_frog_mutations",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        services.messages.add(services.translate("It wasn't easy being green."), "mixed")
        MH.lose_trait(p.actor, "FRESHWATEROSMOSIS")
        MH.lose_trait(p.actor, "PHEROMONE_AMPHIBIAN")
        MH.lose_trait(p.actor, "AMPHIBIAN")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.gain_cloak_of_frog_mutations",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not MH.has_trait(p.actor, "THRESH_BATRACHIAN") then
            MH.grant_mutation(p.actor, "FRESHWATEROSMOSIS")
            MH.grant_mutation(p.actor, "PHEROMONE_AMPHIBIAN")
            MH.grant_mutation(p.actor, "AMPHIBIAN")
            local dur = math.floor(((MH.spell_level(p.actor, "stormshaper_cloak_of_frog") * 3750) + 15000)
                * MH.jm_proficiency_modifier(p.actor, "prof_magic_transformation"))
            hooks.schedule(dur, "magiclysm:encounters_perks.lose_cloak_of_frog_mutations", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.fantasy_species_remove_threshold",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        for _, tid in ipairs(FANTASY_SPECIES_THRESHOLDS) do
            MH.lose_trait(p.actor, tid)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.fantasy_species_remove_threshold_game_start",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_any_trait(p.actor, FANTASY_BUILDS)
    end,
    run = function(p)
        if MH.has_any_trait(p.actor, FANTASY_BUILDS) then
            hooks.call("magiclysm:encounters_perks.fantasy_species_remove_threshold", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.fantasy_species_remove_threshold_recurrence",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_any_trait(p.actor, FANTASY_BUILDS) then
            services.variables.set(p.actor, "eoc_deact:EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_RECURRENCE", 1)
            return false
        end
        hooks.call("magiclysm:encounters_perks.fantasy_species_remove_threshold", { actor = p.actor })
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.fantasy_species_transform_purifier",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_any_trait(p.actor, FANTASY_BUILDS) then
            services.variables.set(p.actor, "eoc_deact:EOC_FANTASY_SPECIES_TRANSFORM_PURIFIER", 1)
            return false
        end
        local purifying = MH.vitamin(p.actor, "mutagen_human")
        MH.set_var(p.actor, "purifying_level", purifying)
        for _, entry in ipairs(PURIFIER_MUTAGEN_MAP) do
            if MH.has_trait(p.actor, entry[1]) then
                local amt = MH.var_num(p.actor, "purifying_level")
                MH.adjust_vitamin(p.actor, "mutagen_human", amt, "-=")
                MH.adjust_vitamin(p.actor, entry[2], amt, "+=")
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.loves_shiny_objects_followup_true",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.set_var(p.actor, "shiny_count", MH.var_num(p.actor, "shiny_count") + 1)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.ravenfolk_hoarder_update",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "RAVENFOLK_BUILD") and MH.var_num(p.actor, "has_ravenfolk_loves_gold_update") ~= 1
    end,
    run = function(p)
        if MH.has_trait(p.actor, "RAVENFOLK_BUILD") and MH.var_num(p.actor, "has_ravenfolk_loves_gold_update") ~= 1 then
            MH.grant_mutation(p.actor, "LOVES_SHINY_OBJECTS")
            MH.lose_trait(p.actor, "HOARDER")
            MH.set_var(p.actor, "has_ravenfolk_loves_gold_update", 1)
            services.messages.add(services.translate("Your ravenfolk traits have been updated."), "mixed")
        end
    end,
})

define_wildshape_cloak(
    "magiclysm:encounters_perks.put_on_wildshape_cloak_bear",
    "magiclysm:encounters_perks.put_on_wildshape_cloak_bear_remove",
    "wildshape_cloak_bear",
    function(actor, idx) MH.apply_size_calories(actor, idx, BEAR_CLOAK_FACTORS, "*=") end,
    function(actor, idx) MH.apply_size_calories(actor, idx, BEAR_CLOAK_FACTORS, "/=") end
)
define_wildshape_cloak(
    "magiclysm:encounters_perks.put_on_wildshape_cloak_deer",
    "magiclysm:encounters_perks.put_on_wildshape_cloak_deer_followup",
    "wildshape_cloak_deer",
    function(actor, idx) apply_mixed_size_calories(actor, idx, DEER_CLOAK_IN_FACTORS) end,
    function(actor, idx) apply_mixed_size_calories(actor, idx, DEER_CLOAK_OUT_FACTORS) end
)
define_wildshape_cloak(
    "magiclysm:encounters_perks.put_on_wildshape_cloak_fish",
    "magiclysm:encounters_perks.put_on_wildshape_cloak_fish_remove",
    "wildshape_cloak_fish",
    function(actor, idx) MH.apply_size_calories(actor, idx, FISH_CLOAK_FACTORS, "/=") end,
    function(actor, idx) MH.apply_size_calories(actor, idx, FISH_CLOAK_FACTORS, "*=") end
)

hooks.define({
    id = "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_apply_flags",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        if not MH.item_has_flag(p.target_item, "SEMITANGIBLE")
            and not MH.item_has_flag(p.target_item, "UNRESTRICTED")
            and not MH.item_has_flag(p.target_item, "INTEGRATED") then
            for _, fg in ipairs(ARMOR_SUBSUME_FLAGS) do
                MH.set_item_flag(p.target_item, fg, true)
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_remove_flags",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        for _, fg in ipairs(ARMOR_SUBSUME_FLAGS) do
            MH.set_item_flag(p.target_item, fg, false)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        for _, item in ipairs(MH.worn_items(p.actor)) do
            hooks.call("magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_apply_flags", {
                actor = p.actor,
                target_item = item,
            })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.shapeshifting_armor_check_return_armor_to_normal",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        for _, item in ipairs(MH.carried_items(p.actor)) do
            if MH.item_has_flag(item, "SHAPESHIFTED_ARMOR") then
                hooks.call("magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_remove_flags", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        return true
    end,
})
