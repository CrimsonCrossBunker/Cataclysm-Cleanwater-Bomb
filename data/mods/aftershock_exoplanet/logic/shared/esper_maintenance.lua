--- Shared Esper psionics formulas, concentration helpers, and data tables.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local M = {}

function M.scaling_factor(intel)
    return (intel + 10) / 20
end

function M.esper_potential_factor(actor)
    if H.has_trait(actor, "ESPER_ADVANCEMENT_OKAY") or H.has_trait(actor, "ESPER_STARTER_ADVANCEMENT_OKAY") then
        return 1
    end
    return 0
end

function M.concentration_trait_bonuses(actor)
    local total = H.has_trait(actor, "INT_ALPHA") and 1 or 0
    if H.has_trait(actor, "NOMAD2") then total = total - 1 end
    if H.has_trait(actor, "NOMAD3") then total = total - 1 end
    if H.has_trait(actor, "PER_SLIME") then total = total - 15 end
    if H.has_proficiency(actor, "prof_concentration_basic") then total = total + 1 end
    if H.has_proficiency(actor, "prof_concentration_intermediate") then total = total + 1 end
    if H.has_proficiency(actor, "prof_concentration_master") then total = total + 2 end
    local eff_penalties = {
        { "hallu", 0, -1 },
        { "winded", 0, -2 },
        { "nausea", 0, -1 },
        { "nausea", 3, -1 },
        { "cold", 1, -1 },
        { "hot", 1, -1 },
        { "asthma", 0, -3 },
        { "datura", 0, -3 },
        { "dazed", 0, -2 },
        { "psi_dazed", 0, -2 },
        { "psi_dazed_zap", 0, -1 },
        { "downed", 0, -2 },
        { "boomered", 0, -1 },
        { "conjunctivitis", 0, -1 },
        { "teargas", 0, -3 },
        { "smoke_eyes", 0, -1 },
        { "smoke_lungs", 0, -2 },
    }
    for _, pen in ipairs(eff_penalties) do
        if H.effect_intensity(actor, pen[1]) > pen[2] then
            total = total + pen[3]
        end
    end
    return total
end

function M.concentration_limit(actor)
    local intel = H.char_stat(actor, "intelligence")
    local bonus = H.var_num(actor, "bonus_concentration_powers", 0)
    return (intel / 4) + bonus + M.concentration_trait_bonuses(actor)
end

function M.maintenance_exp_gain(actor)
    local snap = H.char_snap(actor)
    local eff_focus = (snap and snap.needs and snap.needs.effective_focus) or 0
    local intel = (snap and snap.stats and snap.stats.intelligence) or 0
    local meta = H.skill_level(actor, "metaphysics")
    return (eff_focus / 100) * 80 * ((intel + 10) / 20) * math.min(0.5 + (meta / 20), 1) * M.esper_potential_factor(actor)
end

function M.weariness_cost(difficulty)
    return (12 * (difficulty or 0)) * H.rand_float(0.3, 1.6)
end

function M.adverse_event_roll(actor)
    local num = (H.var_num(actor, "esper_repeated_channeling_value", 0) * 8)
        + (H.var_num(actor, "latest_channeled_power_difficulty", 0) * 3)
        + (H.char_vitamin(actor, "vitamin_afs_maintained_powers") * 20)
    return H.rand_prob(num, 1000)
end

function M.begin_maintenance_tick(actor, spell_id)
    H.set_var(actor, "latest_channeled_power_difficulty", H.spell_difficulty(actor, spell_id, false))
    H.adjust_spell_exp(actor, spell_id, M.maintenance_exp_gain(actor), "+=")
end

function M.maintained_delay(actor, spec)
    local lv = H.spell_level(actor, spec.spell)
    local sf = M.scaling_factor(H.char_stat(actor, "intelligence"))
    local lo = ((lv * spec.slope_min) + spec.base_min) * sf
    local hi = ((lv * spec.slope_max) + spec.base_max) * sf
    if spec.cap then
        lo = math.min(lo, spec.cap)
        hi = math.min(hi, spec.cap)
    end
    return H.rand_int(lo, hi)
end

function M.personal_battery_scanner_delay(actor)
    local lv = H.spell_level(actor, "afs_electrokinetic_personal_battery")
    local sf = M.scaling_factor(H.char_stat(actor, "intelligence"))
    local lo = math.max(60 - ((lv * 2.5) * sf), 5)
    local hi = math.max(240 - ((lv * 5) * sf), 10)
    return H.rand_int(lo, hi)
end

function M.adjust_maintained_powers(actor, delta)
    H.adjust_vitamin(actor, "vitamin_afs_maintained_powers", delta, "+=")
    hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_vs_limit_calculations", { actor = actor })
end

M.CRAFT_BONUS_TRAITS = {
    "AFS_PRECOG_CRAFT_BONUS_01",
    "AFS_PRECOG_CRAFT_BONUS_02",
    "AFS_PRECOG_CRAFT_BONUS_03",
    "AFS_PRECOG_CRAFT_BONUS_04",
    "AFS_PRECOG_CRAFT_BONUS_05",
    "AFS_PRECOG_CRAFT_BONUS_06",
}

M.MAINTAINED_POWERS = {
    {
        spell = "afs_electrokinetic_hacking_interface",
        effect = "effect_afs_electrokin_hacking_interface",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_hacking_interface",
        init_msg = "You now have the ability to hack into nearby electronics.",
        budget_delta_on_init = -1,
        use_begin_helper = true,
        slope_min = 45, base_min = 600, slope_max = 90, base_max = 1800,
        remove_items = {
            "electrokinetic_electrohack_1",
            "electrokinetic_electrohack_2",
            "electrokinetic_electrohack_3",
            "electrokinetic_electrohack_4",
            "electrokinetic_electrohack_5",
        },
        on_initiate = function(actor)
            hooks.call("aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_switcher", { actor = actor })
        end,
    },
    {
        spell = "afs_electrokinetic_personal_battery",
        effect = "effect_afs_electrokin_personal_battery",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_personal_battery",
        init_msg = "The hair on your body stands up on end.",
        budget_delta_on_init = -1,
        use_begin_helper = true,
        slope_min = 45, base_min = 600, slope_max = 90, base_max = 1800, cap = 14400,
        on_initiate = function(actor)
            hooks.schedule(
                M.personal_battery_scanner_delay(actor),
                "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner",
                {},
                { scope = "character", actor = actor }
            )
        end,
    },
    {
        spell = "afs_electrokinetic_see_electric",
        effect = "effect_afs_electrokin_see_electricity",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_see_electricity",
        init_msg = "You open your senses to the flow of current.",
        budget_delta_on_init = 1,
        use_begin_helper = true,
        slope_min = 150, base_min = 900, slope_max = 300, base_max = 1800,
    },
    {
        spell = "afs_precog_craft_bonus",
        effect = "effect_afs_precog_craft_bonus",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_precog_remove_craft_bonus",
        init_msg = "You can see how it all fits together, and how it *should* fit together.",
        budget_delta_on_init = 1,
        use_begin_helper = false,
        slope_min = 250, base_min = 1215, slope_max = 600, base_max = 2700,
        extra_remove_effects = { "effect_afs_precog_craft_bonus_blindness" },
        remove_traits = M.CRAFT_BONUS_TRAITS,
        on_initiate = function(actor)
            hooks.call("aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_switcher", { actor = actor })
        end,
    },
    {
        spell = "afs_precog_danger_sense",
        effect = "effect_afs_precog_danger_sense",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_precog_remove_danger_sense",
        init_msg = "You become preternaturally aware of possible dangers.",
        budget_delta_on_init = 1,
        use_begin_helper = false,
        slope_min = 303, base_min = 1174, slope_max = 1002, base_max = 2232,
    },
    {
        spell = "afs_precog_dodge_bonus",
        effect = "effect_afs_precog_dodge_bonus",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_precog_remove_dodge_bonus",
        init_msg = "You can see a premonition of your enemies' attacks like a ghostly image.",
        budget_delta_on_init = 1,
        use_begin_helper = false,
        slope_min = 9, base_min = 120, slope_max = 17, base_max = 450,
        exclude_from_end_all = true,
        exclusive_removals = {
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_melee_enhance",
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_ranged_enhance",
        },
    },
    {
        spell = "afs_precog_melee_enhance",
        effect = "effect_afs_precog_melee_enhance",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_precog_remove_melee_enhance",
        init_msg = "Distances seem to narrow and your enemies' movements seem to slow as their vulnerabilities are laid bare.",
        budget_delta_on_init = 1,
        use_begin_helper = false,
        slope_min = 9, base_min = 240, slope_max = 28, base_max = 690,
        exclusive_removals = {
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_ranged_enhance",
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_dodge_bonus",
        },
    },
    {
        spell = "afs_precog_ranged_enhance",
        effect = "effect_afs_precog_ranged_enhance",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_precog_remove_ranged_enhance",
        init_msg = "Your enemies seem highlighted against the terrain as you tighten your grip on your weapon.",
        budget_delta_on_init = 1,
        use_begin_helper = false,
        slope_min = 8, base_min = 210, slope_max = 25, base_max = 640,
        exclusive_removals = {
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_melee_enhance",
            "aftershock_exoplanet:esper_psionics.afs_precog_remove_dodge_bonus",
        },
    },
    {
        spell = "afs_telekinetic_momentum",
        effect = "effect_afs_telekinetic_momentum",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_telekin_remove_momentum",
        init_msg = "The air around you feels more yielding.",
        budget_delta_on_init = 1,
        use_begin_helper = true,
        slope_min = 10, base_min = 90, slope_max = 20, base_max = 600,
    },
    {
        spell = "afs_telepathic_mind_sense",
        effect = "effect_afs_telepath_sense_minds",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_telepath_remove_sense_minds",
        init_msg = "You reach out with your powers, looking for nearby minds.",
        budget_delta_on_init = 1,
        use_begin_helper = true,
        slope_min = 26, base_min = 90, slope_max = 131, base_max = 600,
    },
    {
        spell = "afs_telepathic_shield",
        effect = "effect_afs_telepathic_psi_armor",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_telepath_shield_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_telepath_shield_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_telepath_remove_telepathic_shield",
        init_msg = "You begin shielding your thoughts.",
        budget_delta_on_init = 1,
        use_begin_helper = true,
        slope_min = 15, base_min = 180, slope_max = 36, base_max = 720,
    },
    {
        spell = "afs_telepathic_suggestion",
        effect = "effect_afs_telepathic_suggestion",
        maint_id = "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_maintenance",
        init_id = "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_initiate",
        remove_id = "aftershock_exoplanet:esper_psionics.afs_telepath_remove_telepathic_suggestion",
        init_msg = "You prepare to subtly influence others' thoughts.",
        budget_delta_on_init = 1,
        use_begin_helper = true,
        slope_min = 381, base_min = 981, slope_max = 899, base_max = 2520,
    },
}

M.MAINTAINED_LIST_EFFECTS = {
    "effect_afs_electrokin_see_electricity",
    "effect_afs_electrokin_hacking_interface",
    "effect_afs_electrokin_personal_battery",
    "effect_afs_precog_premonition",
    "effect_afs_precog_ranged_enhance",
    "effect_afs_precog_craft_bonus",
    "effect_afs_precog_melee_enhance",
    "effect_afs_telekinetic_momentum",
    "effect_afs_telepath_sense_minds",
    "effect_afs_telepathic_suggestion",
    "effect_afs_telepathic_psi_armor",
}

M.ESPER_SCHOOLS = {
    AFS_ELECTROKINETIC = true,
    AFS_PRECOG = true,
    AFS_TELEKINETIC = true,
    AFS_TELEPATH = true,
}

return M
