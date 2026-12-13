-- Magiclysm arcane casting rules, school learn boosts, and perk level ups.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local ATTUNED_SCHOOL_SET = {
    ALCHEMIST = true, ARTIFICER = true, BIOTEK = true, BLOOD_MAGE = true,
    BOREAL_MAGE = true, CLEANSING_FLAME = true, CRUSADER = true, EARTH_ELEMENTAL = true,
    FIRE_ELEMENTAL = true, FORCE_MAGE = true, GAIAS_CHOSEN = true, GLACIER_MAGE = true,
    GOLEMANCER = true, GRAVITY_MAGE = true, ICE_ELEMENTAL = true, ILLUSIONIST = true,
    MAGNETISM_MAGE = true, OVERCLOCKER = true, PERMAFROST_MAGE = true, RADIATION_MAGE = true,
    SHAMAN = true, SHAPESHIFTER = true, SOULFIRE = true, STORMCALLER = true,
    STORM_ELEMENTAL = true, SUN_MAGE = true, TUNDRA_MAGE = true, VOID_MAGE = true,
    VULCANIST = true, WITHER_MAGE = true,
}

local BASE_SCHOOL_SET = {
    ANIMIST = true, BIOMANCER = true, DRUID = true, EARTHSHAPER = true,
    KELVINIST = true, MAGUS = true, STORMSHAPER = true, TECHNOMANCER = true,
}

local function define_no_casting_filter(hook_id, trait_id, flag_name)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        when = function(p)
            return MH.has_trait(p.actor, trait_id)
        end,
        run = function(p)
            if not MH.has_trait(p.actor, trait_id) then
                return
            end
            local opts = { flag_whitelist = flag_name }
            MH.adjust_casting(p.actor, "difficulty", 999, opts)
            MH.adjust_casting(p.actor, "cost", 999, opts)
        end,
    })
end

local function apply_mc_learn_boost(actor, spell_id, cost, min_factor, max_factor, debug_mode)
    if not (actor and type(spell_id) == "string" and spell_id ~= "") then
        return
    end
    local lvl = MH.spell_level(actor, spell_id)
    local exp_delta = MH.spell_exp_for_level(spell_id, lvl + 1) - MH.spell_exp_for_level(spell_id, lvl)
    local focus = MH.char_val_extra(actor, "focus")
    local focus_factor = MH.jm_mc_spell_train_focus_factor(focus, lvl)
    local gain
    if min_factor then
        local cost_factor = MH.jm_mc_spell_cost_train_factor(actor, cost or 0, min_factor, max_factor)
        gain = (exp_delta / cost_factor) * focus_factor
    else
        gain = exp_delta * ((cost or 0) / 5000) * focus_factor
    end
    MH.adjust_spell_exp(actor, spell_id, gain)
    if debug_mode then
        MH.set_global("debug_mc_additional_spell_xp", gain)
        if MH.has_trait(actor, "DEBUG_MC_LEARN_BOOST") then
            services.messages.add(
                MH.expand_template("debug_mc_additional_spell_xp: <global_val:debug_mc_additional_spell_xp>", {
                    ["<global_val:debug_mc_additional_spell_xp>"] = MH.global_num("debug_mc_additional_spell_xp"),
                }),
                "debug"
            )
        end
    end
end

hooks.define({
    id = "magiclysm:arcane_schools.grabbed_arms_makes_somatic_spells_harder",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return (MH.has_effect(p.actor, "grabbed", "arm_r") or MH.has_effect(p.actor, "grabbed", "arm_l"))
            and not MH.char_has_flag(p.actor, "SUBTLE_SPELL")
    end,
    run = function(p)
        if not ((MH.has_effect(p.actor, "grabbed", "arm_r") or MH.has_effect(p.actor, "grabbed", "arm_l"))
            and not MH.char_has_flag(p.actor, "SUBTLE_SPELL")) then
            return
        end
        local delta = (MH.effect_intensity(p.actor, "grabbed", "arm_l") + MH.effect_intensity(p.actor, "grabbed", "arm_r")) / 10
        MH.adjust_casting(p.actor, "difficulty", delta, MH.magiclysm_mod_opts())
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.grabbed_hands_makes_somatic_spells_harder",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return (MH.has_effect(p.actor, "grabbed", "hand_r") or MH.has_effect(p.actor, "grabbed", "hand_l"))
            and not MH.char_has_flag(p.actor, "SUBTLE_SPELL")
    end,
    run = function(p)
        if not ((MH.has_effect(p.actor, "grabbed", "hand_r") or MH.has_effect(p.actor, "grabbed", "hand_l"))
            and not MH.char_has_flag(p.actor, "SUBTLE_SPELL")) then
            return
        end
        local delta = (MH.effect_intensity(p.actor, "grabbed", "hand_l") + MH.effect_intensity(p.actor, "grabbed", "hand_r")) / 5
        MH.adjust_casting(p.actor, "difficulty", delta, MH.magiclysm_mod_opts())
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.broken_limbs_makes_somatic_spells_harder",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return (MH.has_effect(p.actor, "disabled", "arm_r") or MH.has_effect(p.actor, "disabled", "arm_l"))
            and not MH.char_has_flag(p.actor, "SUBTLE_SPELL")
    end,
    run = function(p)
        local r = MH.has_effect(p.actor, "disabled", "arm_r")
        local l = MH.has_effect(p.actor, "disabled", "arm_l")
        if (r or l) and not MH.char_has_flag(p.actor, "SUBTLE_SPELL") then
            MH.adjust_casting(p.actor, "difficulty", (r and l) and 30 or 10, MH.magiclysm_mod_opts())
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mana_overload_makes_spells_more_difficult",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_mana_overload")
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_mana_overload") then
            MH.adjust_casting(p.actor, "difficulty", MH.effect_intensity(p.actor, "effect_mana_overload"), MH.magiclysm_mod_opts())
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost",
    kind = "action",
    params = { actor = "character?", cost = "number?", school = "string?", spell = "string?" },
    when = function(p)
        return BASE_SCHOOL_SET[p.school or ""] == true
    end,
    run = function(p)
        if BASE_SCHOOL_SET[p.school or ""] == true then
            apply_mc_learn_boost(p.actor, p.spell, p.cost, 16, 65, false)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_attuned",
    kind = "action",
    params = { actor = "character?", cost = "number?", school = "string?", spell = "string?" },
    when = function(p)
        return ATTUNED_SCHOOL_SET[p.school or ""] == true
    end,
    run = function(p)
        if ATTUNED_SCHOOL_SET[p.school or ""] == true then
            apply_mc_learn_boost(p.actor, p.spell, p.cost, 20, 75, false)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_biotek",
    kind = "action",
    params = { actor = "character?", cost = "number?", school = "string?", spell = "string?" },
    when = function(p)
        return p.school == "BIOTEK"
    end,
    run = function(p)
        if p.school == "BIOTEK" then
            apply_mc_learn_boost(p.actor, p.spell, p.cost, nil, nil, false)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_classless",
    kind = "action",
    params = { actor = "character?", cost = "number?", spell = "string?" },
    when = function(p)
        return MH.var_str(p.actor, "school") == "NONE"
    end,
    run = function(p)
        if MH.var_str(p.actor, "school") == "NONE" then
            apply_mc_learn_boost(p.actor, p.spell, p.cost, 16, 65, true)
        end
    end,
})

define_no_casting_filter("magiclysm:arcane_schools.no_casting_conveyance_spells_effects", "NO_CASTING_CONVEYANCE_SPELLS", "CONVEYANCE_SPELL")

define_no_casting_filter("magiclysm:arcane_schools.no_casting_enervation_spells_effects", "NO_CASTING_ENERVATION_SPELLS", "ENERVATION_SPELL")

define_no_casting_filter("magiclysm:arcane_schools.no_casting_restoration_spells_effects", "NO_CASTING_RESTORATION_SPELLS", "RESTORATION_SPELL")

define_no_casting_filter("magiclysm:arcane_schools.no_casting_transformation_spells_effects", "NO_CASTING_TRANSFORMATION_SPELLS", "TRANSFORMATION_SPELL")

hooks.define({
    id = "magiclysm:arcane_schools.kelvinist_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "KELVINIST")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "KELVINIST") then
            local boost = MH.carried_item_count(p.actor, "kelvinist_booster_1_active")
                + (MH.carried_item_count(p.actor, "kelvinist_booster_2_active") * 2)
            MH.apply_school_level_boost(p.actor, "KELVINIST", boost)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.magus_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "MAGUS")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "MAGUS") then
            local boost = MH.carried_item_count(p.actor, "magus_booster_1_active")
                + (MH.carried_item_count(p.actor, "magus_booster_2_active") * 2)
            MH.apply_school_level_boost(p.actor, "MAGUS", boost)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.stormshaper_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "STORMSHAPER") and MH.is_outside(p.actor)
    end,
    run = function(p)
        if MH.has_trait(p.actor, "STORMSHAPER") and MH.is_outside(p.actor) then
            MH.apply_school_level_boost(p.actor, "STORMSHAPER", MH.weather_precip() * 2)
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.technomancer_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "TECHNOMANCER")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "TECHNOMANCER") then
            local eff = math.max(0, MH.effect_intensity(p.actor, "technomancer_cl_booster_effect"))
            local raw = eff + (MH.carried_charges(p.actor, "technomancer_booster_2_active") / 5)
            MH.apply_school_level_boost(p.actor, "TECHNOMANCER", raw)
            local capped = MH.jm_limit_caster_level_boost(
                MH.var_num(p.actor, "level_boost"),
                MH.school_level(p.actor, "TECHNOMANCER")
            )
            MH.set_var(p.actor, "doodad_boost", math.max(0, capped - eff))
        end
    end,
})

hooks.define({
    id = "magiclysm:arcane_schools.technomancer_caster_level_boost_finish_casting",
    kind = "action",
    params = { actor = "character?", school = "string?" },
    when = function(p)
        return MH.has_trait(p.actor, "TECHNOMANCER") and p.school == "TECHNOMANCER"
    end,
    run = function(p)
        if MH.has_trait(p.actor, "TECHNOMANCER") and p.school == "TECHNOMANCER" then
            MH.consume_item(p.actor, "technomancer_booster_2_active", 0, math.floor(MH.var_num(p.actor, "doodad_boost")) * 5)
        end
    end,
})

MH.define_perk_level_up("magiclysm:arcane_schools.perk_caster_level_up_kelvinist", "perk_caster_level_up_kelvinist", "KELVINIST")

MH.define_perk_level_up("magiclysm:arcane_schools.perk_caster_level_up_magus", "perk_caster_level_up_magus", "MAGUS")

MH.define_perk_level_up("magiclysm:arcane_schools.perk_caster_level_up_stormshaper", "perk_caster_level_up_stormshaper", "STORMSHAPER")

MH.define_perk_level_up("magiclysm:arcane_schools.perk_caster_level_up_technomancer", "perk_caster_level_up_technomancer", "TECHNOMANCER")
