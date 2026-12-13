local core = require("logic.shared.core")

local formulas = {}

local BLOODTHORNE_TRAITS = {
    "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT",
    "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP",
    "BLOODTHORNE_DRUID_REGAIN_BLOOD",
    "BLOODTHORNE_DRUID_BONUS_MANA_REGEN",
    "BLOODTHORNE_DRUID_PREVENT_VAMPIRISM",
    "BLOODTHORNE_DRUID_STOP_BLEEDING",
    "BLOODTHORNE_DRUID_WHIP_TARGETS_IN_NATURE",
    "BLOODTHORNE_DRUID_REDUCED_PAIN_PENALTIES",
    "BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD",
    "BLOODTHORNE_DRUID_SUMMON_THORNHOUND",
    "BLOODTHORNE_DRUID_SLOWER_BLEEDING",
    "BLOODTHORNE_DRUID_CREATE_THORN_PRISON",
}

local PARACLESIAN_THRESH_TRAITS = {
    "THRESH_ARVORE",
    "THRESH_IERDE",
    "THRESH_HOMULLUS",
    "THRESH_SALAMANDER",
    "THRESH_SYLPH",
    "THRESH_UNDINE",
}

local VAMPIRE_TIER_1 = {
    "EYEGLEAM", "BLOOD_FUN", "STAMINAFORBLOOD", "COMMUNE_NIGHT",
    "VAMPIRIC_STRENGTH", "VAMPIRIC_RESILIENCE", "VAMPIRE_HEIGHTENED_SENSES",
    "VAMPIRE_HEALTH_BONUS", "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT",
    "VAMPIRE_SILENT_MOVE", "DHAMPIR_REDUCED_COLD_TEMPS",
}

local VAMPIRE_TIER_2 = {
    "BLOODHEAL", "COAGULANTWEAVE", "VAMPIRIC_DODGE", "VAMPIRE_FEAR_GAZE",
    "VAMPIRE_WALK_ON_WALLS", "VAMPIRE_BEAST_CLAWS", "VAMPIRIC_STEALTH_BONUS",
    "VAMPIRE_SEE_HEAT", "VAMPIRE_FEIGN_DEATH", "VAMPIRE_BLOOD_TEMPORARY_BOOST",
    "EYEGLEAM_UPGRADE", "VAMPIRE_SEE_THROUGH_NIGHT_EYES", "BLOOD_FUN_UPGRADE",
    "VAMPIRE_SILENT_MOVE_UPGRADE", "DHAMPIR_FANGS", "DHAMPIR_SLOWFALL",
    "DHAMPIR_RESIST_DISEASE_POISON_INFECTION", "DHAMPIR_BLACKEN_SOUL_ARION",
}

local VAMPIRE_TIER_3 = {
    "BLOODHASTE", "HYPNOTIC_GAZE", "MAGICFORBLOOD", "VAMPIRE_COMMAND_BEAST",
    "VAMPIRE_EARTH_SLUMBER", "VAMPIRE_CARDIO_BONUS", "VAMPIRE_MOTION_ALARM",
    "VAMPIRE_BONUS_HP", "VAMPIRE_STORE_MORE_BLOOD", "VAMPIRE_INSTANT_BLEED",
    "VAMPIRE_BIG_STOMACH", "VAMPIRE_DETECT_VAMPIRES", "DHAMPIR_REDUCED_PAIN",
    "DHAMPIR_MEND_WOUNDS_FASTER", "DHAMPIR_AVOID_EAT_SLEEP_DRINK",
}

local VAMPIRE_TIER_4 = {
    "TRUE_VAMPIRE_POWER", "VAMPIRE_TORPOR", "VAMPIRE_DOMINATE",
    "VAMPIRE_NO_BREATHE", "VAMPIRE_NO_ILLNESS", "VAMPIRE_BAT_FORM",
    "VAMPIRE_WOLF_FORM", "VAMPIRE_MIST_FORM", "VAMPIRE_STORE_MORE_BLOOD_UPGRADE",
    "VAMPIRE_INVISIBLE_IN_DARK", "VAMPIRE_NO_ILLNESS_UPGRADE",
    "VAMPIRE_FORM_UPGRADE", "VAMPIRE_BLOOD_FOR_POTENCY",
}

local VAMPIRE_TIER_5 = {
    "VAMPIRE_MASTER_MORTAL_MIND", "VAMPIRE_DISTILLATE_INNER_BLOOD",
    "VAMPIRE_SHADOW_FORM", "VAMPIRE_LAST_BREATH_MIST", "VAMPIRE_IRON_MIND",
    "VAMPIRE_BLIND_THE_SUN", "VAMPIRE_HEAL_IN_DARK", "VAMPIRE_DRINK_VAMPIRE_BLOOD",
    "VAMPIRE_GAIN_BLOOD_GIFTS", "VAMPIRE_LAST_BREATH_MIST_UPGRADE",
    "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE",
}

local WEREWOLF_TIER_1 = {
    "WEREWOLF_SMELL_NEARBY_ENEMIES", "WEREWOLF_NO_SCENT",
    "WEREWOLF_ILLUMINATE_TARGET", "WEREWOLF_FRIEND_TO_ANIMALS",
    "WEREWOLF_SMASH_TERRAIN", "WEREWOLF_CLIMB_IN_WOLF_FORM",
}

local WEREWOLF_TIER_2 = {
    "WEREWOLF_SENSE_SPIRITS_AND_ALIENS", "WEREWOLF_STUN_MACHINE",
    "WEREWOLF_EXTRA_WEAKPOINT_HITS", "WEREWOLF_FAR_JUMP",
    "WEREWOLF_CAMOUFLAGE_COAT",
}

local WEREWOLF_TIER_3 = {
    "WEREWOLF_PARTIAL_SHIFT", "WEREWOLF_SILVER_CLAWS",
    "WEREWOLF_MANA_BONUS_AFTER_KILL", "WEREWOLF_STRENGTH_BONUS",
    "WEREWOLF_BATTLE_FURY",
}

local WEREWOLF_TIER_4 = {
    "WEREWOLF_SUPER_FAST_REGENERATION", "WEREWOLF_SUMMON_FOG",
    "WEREWOLF_MOON_ARMOR",
}

local WEREWOLF_TIER_5 = {
    "WEREWOLF_TRANSFORM_INTO_PRIMAL_FORM", "WEREWOLF_CLOSE_TEAR_IN_REALITY",
    "WEREWOLF_WALK_THROUGH_WALLS", "WEREWOLF_SUMMON_SHADOW_PACK",
}

local CHRONO_TOGGLED_EFFECTS = {
    "effect_xedra_chronomancer_chronal_accel",
    "effect_xedra_chronomancer_destabilizing_strikes",
    "effect_xedra_chronomancer_stabilize_timeline",
    "effect_xedra_chronomancer_reverse_entropy",
    "effect_xedra_chronomancer_stable_timeloop",
}

local function sum_traits(actor, list)
    local total = 0
    for _, trait_id in ipairs(list) do
        total = total + core.has_trait(actor, trait_id)
    end
    return total
end

function formulas.addiction_rational(arg0, arg1, arg2)
    return (arg0 / math.max(1, (arg0 - (arg1 * arg2)))) - 1
end

function formulas.bloodthorn_druid_traits_sum(actor)
    return sum_traits(actor, BLOODTHORNE_TRAITS)
end

function formulas.lilin_has_ruach_efficiency(actor)
    local vit_bonus = math.max((core.vitamin(actor, "lilin_ruach_vitamin") - 3500) / 12000, 0)
    local reduction = math.min(
        (core.has_trait(actor, "LILIN_RUACH_EFFICIENCY") * 0.15)
            + (core.has_trait(actor, "LILIN_RUACH_EFFICIENCY_UPGRADE") * 0.15)
            + (core.has_trait(actor, "LILIN_RUACH_EFFICIENCY_UPGRADE") * vit_bonus),
        0.33
    )
    return 1 - reduction
end

function formulas.paraclesian_post_threshold_doubler(actor, base)
    return base + sum_traits(actor, PARACLESIAN_THRESH_TRAITS)
end

function formulas.scaling_factor(stat_val)
    return (stat_val + 10) / 20
end

function formulas.selkie_has_weather_mastery(actor)
    return 1 + (core.has_trait(actor, "SELKIE_CHANGE_WEATHER_MASTER") * 1.5)
end

function formulas.spell_train_factor(actor, arg0)
    return ((core.has_trait(actor, "EATER") * 500) + 1000) / ((arg0 > 0) and (arg0 + 40) or 0)
end

function formulas.vampire_total_tier_one_traits(actor)
    return sum_traits(actor, VAMPIRE_TIER_1)
end

function formulas.vampire_total_tier_one_traits_plus_potency(actor)
    return formulas.vampire_total_tier_one_traits(actor)
        + core.effect_intensity(actor, "effect_player_anathema_potency_boost")
end

function formulas.vampire_total_tier_two_traits(actor)
    return sum_traits(actor, VAMPIRE_TIER_2)
end

function formulas.vampire_total_tier_three_traits(actor)
    return sum_traits(actor, VAMPIRE_TIER_3)
end

function formulas.vampire_total_tier_four_traits(actor)
    return sum_traits(actor, VAMPIRE_TIER_4)
end

function formulas.vampire_total_tier_four_traits_plus_potence(actor)
    return formulas.vampire_total_tier_four_traits(actor)
        + (core.has_trait(actor, "TRUE_VAMPIRE_POWER") * 5)
end

function formulas.vampire_total_tier_five_traits(actor)
    return sum_traits(actor, VAMPIRE_TIER_5)
end

function formulas.vampire_total_tier_five_traits_plus_cauldron(actor)
    return formulas.vampire_total_tier_five_traits(actor)
        + (core.has_trait(actor, "VAMPIRE_BLOOD_FOR_POTENCY_REAL") * 10)
end

function formulas.vampire_bloodthorne_maximal_cure_damage(actor)
    return (core.has_trait(actor, "VAMPIRE") * 20)
        + (core.has_trait(actor, "VAMPIRE2") * 20)
        + (core.has_trait(actor, "VAMPIRE3") * 20)
        + formulas.vampire_total_tier_one_traits(actor)
        + (formulas.vampire_total_tier_two_traits(actor) * 2)
        + (formulas.vampire_total_tier_three_traits(actor) * 3)
end

function formulas.werewolf_tier_one_traits(actor)
    return sum_traits(actor, WEREWOLF_TIER_1)
end

function formulas.werewolf_tier_two_traits(actor)
    return sum_traits(actor, WEREWOLF_TIER_2)
end

function formulas.werewolf_tier_three_traits(actor)
    return sum_traits(actor, WEREWOLF_TIER_3)
end

function formulas.werewolf_tier_four_traits(actor)
    return sum_traits(actor, WEREWOLF_TIER_4)
end

function formulas.werewolf_tier_five_traits(actor)
    return sum_traits(actor, WEREWOLF_TIER_5)
end

function formulas.xedra_chron_toggled_spell_count(actor)
    local cnt = 0
    for _, eff in ipairs(CHRONO_TOGGLED_EFFECTS) do
        if core.effect_intensity(actor, eff) > 0 then
            cnt = cnt + 1
        end
    end
    return cnt
end

function formulas.xedra_chronomancer_level(actor, mult)
    return (2 * core.stat(actor, "intelligence")) * mult
end

function formulas.dreamer_level(actor, mult)
    return (core.stat(actor, "intelligence") + core.stat(actor, "perception")) * mult
end

function formulas.stat_to_level(actor, field, mult)
    return (core.stat(actor, field) * 1.5) * mult
end

function formulas.spell_time(arg0)
    return arg0 * 100
end

function formulas.xe_fey_magick_mana_penalty_secondary(actor)
    return ((1 - (core.mana(actor, "current") / core.mana(actor, "maximum"))) - 0.2) / 1.5
end

function formulas.xe_fey_magick_mana_penalty(actor)
    if core.mana(actor, "current") < (core.mana(actor, "maximum") / 2) then
        return formulas.xe_fey_magick_mana_penalty_secondary(actor)
    end
    return 0
end

return formulas
