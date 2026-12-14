-- Shared psionic calculations, channeling lifecycle helpers, and maintained power
-- registry for MindOverMatter.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local M = {}

local TRAIT_CONCENTRATION_BONUSES = {
    { id = "CONCENTRATION_GOOD",  delta = 1 },
    { id = "CONCENTRATION_BAD",   delta = -1 },
    { id = "INT_ALPHA",           delta = 1 },
    { id = "NOMAD2",              delta = -1 },
    { id = "NOMAD3",              delta = -1 },
    { id = "PER_SLIME",           delta = -15 },
    { id = "PER_INTERSTICE",      delta = 2 },
    { id = "CONCENTRATION_DEBUG", delta = 50 },
}

local PROF_CONCENTRATION_BONUSES = {
    { id = "prof_concentration_basic",        delta = 1 },
    { id = "prof_concentration_intermediate", delta = 1 },
    { id = "prof_concentration_master",       delta = 2 },
}

local EFFECT_CONCENTRATION_PENALTIES = {
    { id = "effect_disease_psionic_drain",            gt = 4,  delta = -1 },
    { id = "effect_disease_psionic_drain",            gt = 10, delta = -1 },
    { id = "effect_psi_studying_power",               gt = 0,  delta = -2 },
    { id = "effect_psi_learning_new_power",           gt = 0,  delta = -3 },
    { id = "hallu",                                   gt = 0,  delta = -1 },
    { id = "winded",                                  gt = 0,  delta = -2 },
    { id = "nausea",                                  gt = 0,  delta = -1 },
    { id = "nausea",                                  gt = 3,  delta = -1 },
    { id = "cold",                                    gt = 1,  delta = -1 },
    { id = "hot",                                     gt = 1,  delta = -1 },
    { id = "asthma",                                  gt = 0,  delta = -3 },
    { id = "datura",                                  gt = 0,  delta = -3 },
    { id = "dazed",                                   gt = 0,  delta = -2 },
    { id = "psi_dazed",                               gt = 0,  delta = -2 },
    { id = "psi_dazed_zap",                           gt = 0,  delta = -1 },
    { id = "downed",                                  gt = 0,  delta = -2 },
    { id = "boomered",                                gt = 0,  delta = -1 },
    { id = "conjunctivitis",                          gt = 0,  delta = -1 },
    { id = "teargas",                                 gt = 0,  delta = -3 },
    { id = "smoke_eyes",                              gt = 0,  delta = -1 },
    { id = "smoke_lungs",                             gt = 0,  delta = -2 },
    { id = "effect_whispering_amalgamation_whispers", gt = 0,  delta = -2 },
}

local WEARINESS_TIERS = {
    { id = "weary_1", mult = 0.9 },
    { id = "weary_2", mult = 0.75 },
    { id = "weary_3", mult = 0.6 },
    { id = "weary_4", mult = 0.45 },
    { id = "weary_5", mult = 0.25 },
    { id = "weary_6", mult = 0.25 },
}

local TELEPATHY_KNACK_SPELLS = {
    "telepathic_shield_knack",
    "telepathic_mind_sense_knack",
    "telepathic_morale_knack",
    "telepathic_blast_knack",
    "telepathic_mesmerize_knack",
    "telepathic_animal_mind_control_knack",
    "telepathic_invisibility_knack",
    "telepathic_blast_radius_knack",
}

M.ALL_SCHOOL_TRAITS = {
    "BIOKINETIC",
    "CLAIRSENTIENT",
    "ELECTROKINETIC",
    "PHOTOKINETIC",
    "PYROKINETIC",
    "TELEKINETIC",
    "TELEPATH",
    "TELEPORTER",
    "VITAKINETIC",
    "PSYCHIC_KNACK",
}

--- Canonical registry of all maintained powers for cleanup and concentration cancellation menus.
M.MAINTAINED_POWERS = {
    -- Biokinesis
    { hook = "mom:biokinesis.biokin_remove_overcome_pain",      label = "Overcome Pain",            effect = "effect_biokin_overcome_pain" },
    { hook = "mom:biokinesis.biokin_remove_physical_enhance",   label = "Physical Enhancement",     effect = "effect_biokin_physical" },
    { hook = "mom:biokinesis.biokin_remove_breathe_skin",       label = "Oxygen Absorption",        effect = "effect_biokin_breathe_skin" },
    { hook = "mom:biokinesis.biokin_remove_hardened_skin",      label = "Hardened Skin",            effect = "effect_biokin_armor_skin" },
    { hook = "mom:biokinesis.biokin_remove_climate_control",    label = "Temperature Adaptability", effect = "effect_biokin_climate_control" },
    { hook = "mom:biokinesis.biokin_remove_enhance_mobility",   label = "Enhance Mobility",         effect = "effect_biokin_enhance_mobility" },
    { hook = "mom:biokinesis.biokin_remove_guided_evolution",   label = "Guided Evolution",         effect = "effect_biokin_guided_evolution" },
    { hook = "mom:biokinesis.biokin_remove_hammerhand",         label = "Hammerhand",               effect = "effect_biokin_hammerhand" },
    { hook = "mom:biokinesis.biokin_remove_reflex_enhance",     label = "Heightened Reflexes",      effect = "effect_biokin_reflex" },
    { hook = "mom:biokinesis.biokin_remove_metabolism_enhance", label = "Metabolic Hyperefficiency", effect = "effect_biokin_metabolism_enhance", noncombat = true },
    { hook = "mom:biokinesis.biokin_remove_combat_dance",       label = "Combat Dance",             effect = "effect_biokin_combat_dance" },
    { hook = "mom:biokinesis.biokin_remove_perfected_motion",   label = "Perfected Motion",         effect = "effect_biokin_perfected_motion" },
    -- Clairsentience
    { hook = "mom:clairsentience.clair_remove_better_senses",           label = "Heightened Senses",  effect = "effect_clair_better_senses" },
    { hook = "mom:clairsentience.clair_remove_night_eyes",              label = "Night Eyes",         effect = "effect_clair_night_eyes" },
    { hook = "mom:clairsentience.clair_remove_speed_read",              label = "Speed Reader",       effect = "effect_clair_speed_reader", noncombat = true },
    { hook = "mom:clairsentience.clair_remove_danger_sense",            label = "Premonition",        effect = "effect_clair_premonition" },
    { hook = "mom:clairsentience.clair_remove_see_auras",               label = "Aura Sight",         effect = "effect_clair_see_auras", noncombat = true },
    { hook = "mom:clairsentience.clair_remove_ranged_enhance",          label = "Marksman's Eye",     effect = "effect_clair_ranged_enhance" },
    { hook = "mom:clairsentience.clair_remove_sense_hostile_creatures", label = "Sense Hostility",    effect = "effect_clair_sense_hostile_creatures" },
    { hook = "mom:clairsentience.clair_remove_dodge_power",             label = "Combat Sense",       effect = "effect_clair_dodge" },
    { hook = "mom:clairsentience.clair_remove_craft_bonus",             label = "Intuitive Artisan",  effect = "effect_clair_craft_bonus", noncombat = true },
    { hook = "mom:clairsentience.clair_remove_clear_sight",             label = "Clarity",            effect = "effect_clair_clear_sight" },
    { hook = "mom:clairsentience.clair_remove_group_tactics",           label = "Prescient Tactician", effect = "effect_clair_group_tactics_self" },
    -- Electrokinesis
    { hook = "mom:electrokinesis.electrokin_remove_see_electricity",   label = "Spark Sight",          effect = "effect_electrokin_see_electricity" },
    { hook = "mom:electrokinesis.electrokin_remove_zap_enemies",       label = "Electrical Discharge", effect = "effect_electrokin_zap_enemies" },
    { hook = "mom:electrokinesis.electrokin_remove_melee_attacks",     label = "Voltaic Strikes",      effect = "effect_electrokin_melee_attacks" },
    { hook = "mom:electrokinesis.electrokin_remove_hacking_interface", label = "Hacking Interface",    effect = "effect_electrokin_hacking_interface" },
    { hook = "mom:electrokinesis.electrokin_remove_personal_battery",  label = "Electron Overflow",    effect = "effect_electrokin_personal_battery" },
    { hook = "mom:electrokinesis.electrokin_remove_reduce_pain",       label = "Pain Suppression",     effect = "effect_electrokin_reduce_pain" },
    { hook = "mom:electrokinesis.electrokin_remove_speed_boost",       label = "Neuro-acceleration",   effect = "effect_electrokinetic_speed_boost" },
    { hook = "mom:electrokinesis.electrokin_remove_lightning_aura",    label = "Galvanic Aura",        effect = "effect_electrokinetic_lightning_aura" },
    -- Photokinesis
    { hook = "mom:photokinesis.photokin_remove_light_local",    label = "Candle's Glow",      effect = "effect_photokin_light_local", noncombat = true },
    { hook = "mom:photokinesis.photokin_remove_light_dodge",    label = "Trick of the Light", effect = "effect_photokin_dodge" },
    { hook = "mom:photokinesis.photokin_remove_rad_immunity",   label = "Lucent Barrier",     effect = "effect_photokin_light_barrier" },
    { hook = "mom:photokinesis.photokin_remove_camouflage",     label = "Chameleoflage",      effect = "effect_photokin_camouflage" },
    { hook = "mom:photokinesis.photokin_remove_hide_ugly",      label = "Mirror-Mask",        effect = "effect_photokin_hide_ugly", noncombat = true },
    { hook = "mom:photokinesis.photokin_remove_radio",          label = "Radio Transception", effect = "effect_photokinetic_radio", noncombat = true },
    { hook = "mom:photokinesis.photokin_remove_invisibility",   label = "Veil of Light",      effect = "effect_photokin_invisibility" },
    { hook = "mom:photokinesis.photokin_remove_blinding_glare", label = "Blinding Radiance",  effect = "effect_photokin_blinding_glare" },
    -- Pyrokinesis
    { hook = "mom:pyrokinesis.pyro_remove_fire_tool",        label = "Banked Flames",     effect = "effect_pyrokinetic_fire_tool", noncombat = true },
    { hook = "mom:pyrokinesis.pyro_remove_warmth_cloak",     label = "Cloak of Warmth",   effect = "effect_pyrokinetic_cloak" },
    { hook = "mom:pyrokinesis.pyrokin_remove_blazing_aura",  label = "Blazing Aura",      effect = "effect_pyrokinetic_aura" },
    { hook = "mom:pyrokinesis.pyro_remove_torch_weld",       label = "Incandescent Lance", effect = "effect_pyrokinetic_torch_weld", noncombat = true },
    { hook = "mom:pyrokinesis.pyrokin_remove_flame_immunity", label = "Flameshield",      effect = "effect_pyrokin_flame_immunity" },
    -- Telekinesis
    { hook = "mom:telekinesis.telekin_remove_momentum",            label = "Momentum Alteration", effect = "effect_telekinetic_momentum" },
    { hook = "mom:telekinesis.telekin_remove_water_walking",       label = "Water Walking",       effect = "effect_telekinetic_water_walking" },
    { hook = "mom:telekinesis.telekin_remove_lifting_field",       label = "Lifting Field",       effect = "effect_telekinetic_lifting_field" },
    { hook = "mom:telekinesis.telekin_remove_telekinetic_strength", label = "Enhance Strength",   effect = "effect_telekinetic_strength", noncombat = true },
    { hook = "mom:telekinesis.telekin_remove_shield",              label = "Inertial Barrier",    effect = "effect_telekinetic_armor" },
    { hook = "mom:telekinesis.telekin_remove_jacking_tool",        label = "Lift Vehicle",        effect = "effect_telekinetic_vehicle_lift", noncombat = true },
    { hook = "mom:telekinesis.telekin_remove_levitation",          label = "Levitation",          effect = "effect_telekinetic_levitation", noncombat = true },
    -- Telepathy
    { hook = "mom:telepathy.telepath_remove_telepathic_concentration", label = "Concentration Trance", effect = "effect_telepathic_learning_bonus", noncombat = true },
    { hook = "mom:telepathy.telepath_remove_telepathic_shield",        label = "Telepathic Shield",    effect = "effect_telepathic_psi_armor" },
    { hook = "mom:telepathy.telepath_remove_telepathic_morale",        label = "Mood Stabilization",   effect = "effect_telepathic_morale" },
    { hook = "mom:telepathy.telepath_remove_sense_minds",              label = "Sense Minds",          effect = "effect_telepathic_sense_minds" },
    -- Teleportation
    { hook = "mom:teleportation_powers.teleport_remove_ephemeral_walk",        label = "Ephemeral Walk",        effect = "effect_teleport_ephemeral_walk" },
    { hook = "mom:teleportation_powers.teleport_remove_stride",                label = "Extended Stride",       effect = "effect_teleport_stride" },
    { hook = "mom:teleportation_powers.teleport_remove_reactive_displacement", label = "Reactive Displacement", effect = "effect_teleport_reactive_displacement" },
    { hook = "mom:teleportation_powers.teleport_remove_loci_establishment",    label = "Loci Establishment",    effect = "effect_teleport_loci_establishment" },
    { hook = "mom:teleportation_powers.teleport_remove_warped_strikes",        label = "Warped Strikes",        effect = "effect_teleport_warped_strikes" },
    { hook = "mom:teleportation_powers.teleport_remove_warper_combat",         label = "Flickerflash Stance",   effect = "effect_teleport_warper_combat" },
    -- Vitakinesis
    { hook = "mom:vitakinesis.vitakin_remove_slow_bleeding",       label = "Coagulation",              effect = "effect_vitakin_slow_bleeding" },
    { hook = "mom:vitakinesis.vitakin_remove_concentrated_healing", label = "Leukocyte Accumulation",  effect = "effect_vita_concentrated_healing" },
    { hook = "mom:vitakinesis.vitakin_remove_health_power",        label = "Healthy Glow",             effect = "effect_vita_health" },
    { hook = "mom:vitakinesis.vitakin_remove_cure_disease",        label = "Immunostimulus",           effect = "effect_vita_cure_disease" },
    { hook = "mom:vitakinesis.vitakin_remove_increased_hp",        label = "Augment Durability",       effect = "effect_vita_increase_hp" },
    { hook = "mom:vitakinesis.vitakin_remove_no_need_for_sleep",   label = "Selective Autosomnia",     effect = "effect_vitakin_no_need_for_sleep" },
    { hook = "mom:vitakinesis.vitakin_remove_super_heal",          label = "Anabolic Rejuvenation",    effect = "effect_vita_super_heal" },
    { hook = "mom:vitakinesis.vitakin_remove_return_from_death",   label = "Accelerated Resuscitation", effect = "effect_vita_return_from_death" },
}

M.EXTRA_END_EFFECTS = {
    "effect_biokin_sealed",
    "effect_clair_sense_rads_self",
    "effect_clair_perfect_shot",
    "effect_clair_omniscence",
    "effect_photokin_arms",
    "effect_telekinetic_slowfall",
    "effect_telekinetic_aegis",
    "effect_telepath_invisibility",
    "effect_telepath_network_effect",
    "effect_vitakin_purge_rads",
    "effect_psi_intense_concentration",
}

function M.scaling_factor(int_val)
    return hooks.query("mom:math.scaling_factor", { value = int_val or 0 })
end

function M.weariness_power_scaling(actor)
    local mult = 1
    for i = 1, #WEARINESS_TIERS do
        if helpers.effect_intensity(actor, WEARINESS_TIERS[i].id) > -1 then
            mult = mult * WEARINESS_TIERS[i].mult
        end
    end
    return mult
end

function M.concentration_trait_bonuses(actor)
    local bonus = 0
    for i = 1, #TRAIT_CONCENTRATION_BONUSES do
        local e = TRAIT_CONCENTRATION_BONUSES[i]
        if helpers.has_trait(actor, e.id) then
            bonus = bonus + e.delta
        end
    end
    for i = 1, #PROF_CONCENTRATION_BONUSES do
        local e = PROF_CONCENTRATION_BONUSES[i]
        if helpers.has_proficiency(actor, e.id) then
            bonus = bonus + e.delta
        end
    end
    for i = 1, #EFFECT_CONCENTRATION_PENALTIES do
        local e = EFFECT_CONCENTRATION_PENALTIES[i]
        if helpers.effect_intensity(actor, e.id) > e.gt then
            bonus = bonus + e.delta
        end
    end
    return bonus
end

function M.concentration_calculations(actor, snap)
    local s = snap or helpers.char_snap(actor)
    local intel = (s and s.stats and s.stats.intelligence) or 0
    return (intel / 4) + helpers.var_num(actor, "bonus_concentration_powers") + M.concentration_trait_bonuses(actor)
end

function M.concentration_nether_attunement_influences(actor, snap)
    local base = M.concentration_calculations(actor, snap)
    local clamped = base > 1 and base or 1
    local b_mult = helpers.has_proficiency(actor, "prof_concentration_basic") and 0.9 or 1
    local i_mult = helpers.has_proficiency(actor, "prof_concentration_intermediate") and 0.9 or 1
    local m_mult = helpers.has_proficiency(actor, "prof_concentration_master") and 0.8 or 1
    return (clamped * b_mult) + i_mult + m_mult
end

function M.nether_attune_difficulty_scaler(arg0)
    return arg0 * arg0
end

function M.nether_attune_torrential_channeling_influence(actor)
    if not helpers.has_trait(actor, "PSI_TORRENTIAL_CHANNELING_active") then
        return 0
    end
    local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
    return helpers.clamp(drain / 2, 0, 50)
        + helpers.clamp(drain - 100, 0, 100)
        + helpers.clamp((drain - 200) * 2, 0, 100)
end

function M.psionic_power_modifiers(actor, snap)
    local s = snap or helpers.char_snap(actor)
    local intel = (s and s.stats and s.stats.intelligence) or 0
    return M.scaling_factor(intel)
        * helpers.var_num(actor, "nether_attunement_power_scaling")
        * M.weariness_power_scaling(actor)
end

function M.psionic_power_experience_formula(actor, snap)
    local s = snap or helpers.char_snap(actor)
    local eff_focus = (s and s.needs and s.needs.effective_focus) or 0
    local intel = (s and s.stats and s.stats.intelligence) or 0
    local train_speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
    return (eff_focus / 100)
        * 80
        * ((intel + 10) / 20)
        * math.min(0.5 + (helpers.skill_level(actor, "metaphysics") / 20), 1)
        * helpers.var_num(actor, "nether_attunement_power_scaling")
        * train_speed
end

function M.psionics_kcal_cost(actor, difficulty)
    local extra = helpers.effect_intensity(actor, "effect_nether_attunement_extra_kcal") > 0 and 3 or 1
    local heart_fire = helpers.has_trait(actor, "SCEN_HEART_OF_FIRE") and 0.5 or 0
    return (4 * difficulty * helpers.rand_float(0.3, 1.7) * helpers.var_num(actor, "nether_attunement_power_scaling") * extra) + heart_fire
end

function M.int_to_level(actor, snap)
    local s = snap or helpers.char_snap(actor)
    local intel = (s and s.stats and s.stats.intelligence) or 0
    return hooks.query("mom:math.int_to_level", { actor = actor, intelligence = intel, mult = 1 })
end

function M.max_power_level(actor, crystal_flag)
    local bonus = (crystal_flag and helpers.wielded_has_flag(actor, crystal_flag)) and 6 or 0
    return M.int_to_level(actor) + bonus
end

function M.telepathy_knacks_combined_level(actor)
    local total = 0
    for i = 1, #TELEPATHY_KNACK_SPELLS do
        total = total + helpers.spell_level(actor, TELEPATHY_KNACK_SPELLS[i])
    end
    return total
end

local function compute_drain_delay(actor, opts)
    local lvl = helpers.spell_level(actor, opts.spell)
    if opts.knack_spell then
        lvl = lvl + helpers.spell_level(actor, opts.knack_spell)
    end
    local mod = M.psionic_power_modifiers(actor)
    local lo = ((lvl * opts.low_mult) + opts.low_base) * mod
    local hi = ((lvl * opts.high_mult) + opts.high_base) * mod
    if opts.max_delay then
        lo = math.min(lo, opts.max_delay)
        hi = math.min(hi, opts.max_delay)
    end
    return math.max(1, helpers.rand_int(lo, hi))
end

local function schedule_drain(actor, delay_turns, drain_hook)
    hooks.schedule(delay_turns, drain_hook, { actor = actor }, actor and { scope = "character", actor = actor } or nil)
end

--- Periodic maintenance tick for a channeled power. Returns false cleanly when inactive.
function M.maintain_channeled_power(actor, opts)
    local active = opts.has_item and helpers.has_item(actor, opts.has_item) or helpers.has_effect(actor, opts.effect)
    if not active then
        return false
    end

    local diff = opts.difficulty
    if diff == nil then
        if opts.knack_spell and helpers.spell_level(actor, opts.spell) < 1 then
            diff = helpers.spell_difficulty(actor, opts.knack_spell, false)
        else
            diff = helpers.spell_difficulty(actor, opts.spell, false)
        end
    end
    helpers.set_var(actor, "latest_channeled_power_difficulty", diff)

    hooks.call("mom:nether_attunement.psionics_gain_nether_attunement_2", { actor = actor })
    hooks.call("mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator", { actor = actor })

    local exp_gain = M.psionic_power_experience_formula(actor)
    local exp_spell = opts.exp_spell or opts.spell
    if opts.knack_spell and not opts.exp_spell and helpers.spell_level(actor, exp_spell) < 1 then
        helpers.adjust_spell_exp(actor, opts.knack_spell, exp_gain, "+=")
    else
        helpers.adjust_spell_exp(actor, exp_spell, exp_gain, "+=")
    end

    hooks.call("mom:psionic_maintenance.power_maintenance_concentration_check", { actor = actor })
    schedule_drain(actor, compute_drain_delay(actor, opts), opts.drain_hook)
    return true
end

--- Starts channeling a maintained power, updates maintenance counter, and schedules first drain.
function M.start_channeled_power(actor, opts)
    if opts.message and not opts.message_after_maintenance then
        helpers.msg(opts.message, opts.message_type or "good", actor)
    end
    if opts.add_before_maintenance and opts.effect then
        helpers.add_effect(actor, opts.effect, -1)
    end
    for _ = 1, (opts.maintenance or 1) do
        hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
    end
    if opts.message and opts.message_after_maintenance then
        helpers.msg(opts.message, opts.message_type or "good", actor)
    end
    if not opts.add_before_maintenance and opts.effect then
        helpers.add_effect(actor, opts.effect, -1)
    end
    if opts.remove_effect then
        helpers.remove_effect(actor, opts.remove_effect)
    end
    if opts.spawn_item then
        helpers.spawn_item(actor, opts.spawn_item, 1, false, true, nil)
    end
    schedule_drain(actor, compute_drain_delay(actor, opts), opts.drain_hook)
    return true
end

--- Ends a channeled power when active, decrementing `vitamin_maintained_powers` and cleaning effects/items/traits.
function M.end_channeled_power(actor, opts)
    if not helpers.has_effect(actor, opts.effect) then
        return false
    end
    if opts.message then
        helpers.msg(opts.message, opts.message_type or "good", actor)
    end
    local function do_cleanup()
        if opts.remove_items then
            for i = 1, #opts.remove_items do
                helpers.remove_item(actor, opts.remove_items[i])
            end
        end
        if opts.remove_effects then
            local bp = opts.remove_bodypart
            for i = 1, #opts.remove_effects do
                helpers.remove_effect(actor, opts.remove_effects[i], bp)
            end
        else
            helpers.remove_effect(actor, opts.effect)
        end
        if opts.lose_traits then
            for i = 1, #opts.lose_traits do
                helpers.lose_trait(actor, opts.lose_traits[i])
            end
        end
    end
    if opts.remove_before_maintenance then
        do_cleanup()
    end
    for _ = 1, (opts.maintenance or 1) do
        hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
    end
    if not opts.remove_before_maintenance then
        do_cleanup()
    end
    return true
end

function M.apply_nether_attunement_scaling_table(actor, tiers)
    local val = tiers[helpers.vitamin(actor, "vitamin_psionic_drain")]
    if val ~= nil then
        helpers.set_var(actor, "nether_attunement_power_scaling", val)
    end
end

function M.check_nether_matrix_crystal(actor, flag_id)
    local held = helpers.wielded_has_flag(actor, flag_id)
    if held then
        hooks.call("mom:matrix_awakening.powers_in_nether_holding_matrix_crystal_warning", { actor = actor })
    else
        hooks.call("mom:matrix_awakening.powers_in_nether_not_holding_matrix_crystal_warning", { actor = actor })
    end
    hooks.call("mom:psionic_learning.powers_in_nether_location_checker", { actor = actor })
    return held
end

--- Evaluates a nether/drain consequence gate and either rolls/applies it or
--- falls back to re-rolling the master weighted consequence dispatcher.
function M.run_drain_consequence(actor, p, gate_ok, prob_fn, apply_fn, include_torrential)
    local school = type(p) == "table" and p.school or ""
    if gate_ok then
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local chance = prob_fn(drain, diff, actor, p) + M.nether_attune_difficulty_scaler(diff)
        if include_torrential ~= false then
            chance = chance + M.nether_attune_torrential_channeling_influence(actor)
        end
        if helpers.prob(chance, 1000) then
            apply_fn(drain, actor, p)
        end
        return true
    end
    hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", {
        actor = actor,
        school = school,
    })
    return false
end

return M
