-- Xedra_Evolved shared dialogue helpers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

if H.spawn_monster_pop == nil then
    H.spawn_monster_pop = function(actor, mon_id, count, min_r, max_r)
        local s = H.char_snap(actor)
        if not s or not s.creature then return end
        local gid = H.safe_id("monster", mon_id) or H.safe_id("monster_group", mon_id)
        if not gid then return end
        services.spawns.population(gid, s.creature.position, {
            count = math.floor(count),
            min_radius = math.floor(min_r),
            max_radius = math.floor(max_r),
        })
    end
end

if H.jmath_xedra_chronomancer_level == nil then
    H.jmath_xedra_chronomancer_level = function(ctx, _0)
        return ((2 * H.char_stat(H.u(ctx), "intelligence")) * _0)
    end
end

if H.jmath_spell_train_factor == nil then
    H.jmath_spell_train_factor = function(ctx, _0)
        return (((H.char_has_trait(H.u(ctx), "EATER") * 500) + 1000) / ((_0 > 0) and (_0 + 40) or (0)))
    end
end

if H.jmath_vampire_total_tier_one_traits == nil then
    H.jmath_vampire_total_tier_one_traits = function(ctx)
        return ((((((((((H.char_has_trait(H.u(ctx), "EYEGLEAM") + H.char_has_trait(H.u(ctx), "BLOOD_FUN")) + H.char_has_trait(H.u(ctx), "STAMINAFORBLOOD")) + H.char_has_trait(H.u(ctx), "COMMUNE_NIGHT")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_STRENGTH")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_RESILIENCE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_HEIGHTENED_SENSES")) + H.char_has_trait(H.u(ctx), "VAMPIRE_HEALTH_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE")) + H.char_has_trait(H.u(ctx), "DHAMPIR_REDUCED_COLD_TEMPS"))
    end
end

if H.jmath_vampire_total_tier_one_traits_plus_potency == nil then
    H.jmath_vampire_total_tier_one_traits_plus_potency = function(ctx)
        return (H.jmath_vampire_total_tier_one_traits(ctx) + H.creature_effect_intensity(H.u(ctx), "effect_player_anathema_potency_boost"))
    end
end

if H.jmath_vampire_total_tier_two_traits == nil then
    H.jmath_vampire_total_tier_two_traits = function(ctx)
        return (((((((((((((((((H.char_has_trait(H.u(ctx), "BLOODHEAL") + H.char_has_trait(H.u(ctx), "COAGULANTWEAVE")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_DODGE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_FEAR_GAZE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_WALK_ON_WALLS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_STEALTH_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SEE_HEAT")) + H.char_has_trait(H.u(ctx), "VAMPIRE_FEIGN_DEATH")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BLOOD_TEMPORARY_BOOST")) + H.char_has_trait(H.u(ctx), "EYEGLEAM_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SEE_THROUGH_NIGHT_EYES")) + H.char_has_trait(H.u(ctx), "BLOOD_FUN_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE_UPGRADE")) + H.char_has_trait(H.u(ctx), "DHAMPIR_FANGS")) + H.char_has_trait(H.u(ctx), "DHAMPIR_SLOWFALL")) + H.char_has_trait(H.u(ctx), "DHAMPIR_RESIST_DISEASE_POISON_INFECTION")) + H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION"))
    end
end

if H.jmath_vampire_total_tier_three_traits == nil then
    H.jmath_vampire_total_tier_three_traits = function(ctx)
        return ((((((((((((((H.char_has_trait(H.u(ctx), "BLOODHASTE") + H.char_has_trait(H.u(ctx), "HYPNOTIC_GAZE")) + H.char_has_trait(H.u(ctx), "MAGICFORBLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_COMMAND_BEAST")) + H.char_has_trait(H.u(ctx), "VAMPIRE_EARTH_SLUMBER")) + H.char_has_trait(H.u(ctx), "VAMPIRE_CARDIO_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_MOTION_ALARM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BONUS_HP")) + H.char_has_trait(H.u(ctx), "VAMPIRE_STORE_MORE_BLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_INSTANT_BLEED")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BIG_STOMACH")) + H.char_has_trait(H.u(ctx), "VAMPIRE_DETECT_VAMPIRES")) + H.char_has_trait(H.u(ctx), "DHAMPIR_REDUCED_PAIN")) + H.char_has_trait(H.u(ctx), "DHAMPIR_MEND_WOUNDS_FASTER")) + H.char_has_trait(H.u(ctx), "DHAMPIR_AVOID_EAT_SLEEP_DRINK"))
    end
end

if H.jmath_vampire_total_tier_four_traits == nil then
    H.jmath_vampire_total_tier_four_traits = function(ctx)
        return ((((((((((((H.char_has_trait(H.u(ctx), "TRUE_VAMPIRE_POWER") + H.char_has_trait(H.u(ctx), "VAMPIRE_TORPOR")) + H.char_has_trait(H.u(ctx), "VAMPIRE_DOMINATE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_NO_BREATHE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_NO_ILLNESS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BAT_FORM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_WOLF_FORM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_MIST_FORM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_STORE_MORE_BLOOD_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_INVISIBLE_IN_DARK")) + H.char_has_trait(H.u(ctx), "VAMPIRE_NO_ILLNESS_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_FORM_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BLOOD_FOR_POTENCY"))
    end
end

if H.jmath_vampire_total_tier_four_traits_plus_potence == nil then
    H.jmath_vampire_total_tier_four_traits_plus_potence = function(ctx)
        return (H.jmath_vampire_total_tier_four_traits(ctx) + (H.char_has_trait(H.u(ctx), "TRUE_VAMPIRE_POWER") * 5))
    end
end

if H.jmath_vampire_total_tier_five_traits == nil then
    H.jmath_vampire_total_tier_five_traits = function(ctx)
        return ((((((((((H.char_has_trait(H.u(ctx), "VAMPIRE_MASTER_MORTAL_MIND") + H.char_has_trait(H.u(ctx), "VAMPIRE_DISTILLATE_INNER_BLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SHADOW_FORM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_LAST_BREATH_MIST")) + H.char_has_trait(H.u(ctx), "VAMPIRE_IRON_MIND")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BLIND_THE_SUN")) + H.char_has_trait(H.u(ctx), "VAMPIRE_HEAL_IN_DARK")) + H.char_has_trait(H.u(ctx), "VAMPIRE_DRINK_VAMPIRE_BLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_GAIN_BLOOD_GIFTS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_LAST_BREATH_MIST_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE"))
    end
end

if H.jmath_vampire_total_tier_five_traits_plus_cauldron == nil then
    H.jmath_vampire_total_tier_five_traits_plus_cauldron = function(ctx)
        return (H.jmath_vampire_total_tier_five_traits(ctx) + (H.char_has_trait(H.u(ctx), "VAMPIRE_BLOOD_FOR_POTENCY_REAL") * 10))
    end
end

if H.jmath_xe_fey_magick_mana_penalty_secondary == nil then
    H.jmath_xe_fey_magick_mana_penalty_secondary = function(ctx)
        return (((1 - (H.char_mana(H.u(ctx), "current") / H.char_mana(H.u(ctx), "maximum"))) - 0.2) / 1.5)
    end
end

if H.jmath_xe_fey_magick_mana_penalty == nil then
    H.jmath_xe_fey_magick_mana_penalty = function(ctx)
        return ((H.char_mana(H.u(ctx), "current") < (H.char_mana(H.u(ctx), "maximum") / 2)) and (H.jmath_xe_fey_magick_mana_penalty_secondary(ctx)) or (0))
    end
end

if H._jm_vampire_bloodthorne_maximal_cure_damage == nil then
H._jm_vampire_bloodthorne_maximal_cure_damage = function(ctx)
    return ((((((H.char_has_trait(H.u(ctx), "VAMPIRE") * 20) + (H.char_has_trait(H.u(ctx), "VAMPIRE2") * 20)) + (H.char_has_trait(H.u(ctx), "VAMPIRE3") * 20)) + H._jm_vampire_total_tier_one_traits(ctx)) + (H._jm_vampire_total_tier_two_traits(ctx) * 2)) + (H._jm_vampire_total_tier_three_traits(ctx) * 3))
end
end

if H._jm_vampire_total_tier_one_traits == nil then
H._jm_vampire_total_tier_one_traits = function(ctx)
    return ((((((((((H.char_has_trait(H.u(ctx), "EYEGLEAM") + H.char_has_trait(H.u(ctx), "BLOOD_FUN")) + H.char_has_trait(H.u(ctx), "STAMINAFORBLOOD")) + H.char_has_trait(H.u(ctx), "COMMUNE_NIGHT")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_STRENGTH")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_RESILIENCE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_HEIGHTENED_SENSES")) + H.char_has_trait(H.u(ctx), "VAMPIRE_HEALTH_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE")) + H.char_has_trait(H.u(ctx), "DHAMPIR_REDUCED_COLD_TEMPS"))
end
end

if H._jm_vampire_total_tier_three_traits == nil then
H._jm_vampire_total_tier_three_traits = function(ctx)
    return ((((((((((((((H.char_has_trait(H.u(ctx), "BLOODHASTE") + H.char_has_trait(H.u(ctx), "HYPNOTIC_GAZE")) + H.char_has_trait(H.u(ctx), "MAGICFORBLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_COMMAND_BEAST")) + H.char_has_trait(H.u(ctx), "VAMPIRE_EARTH_SLUMBER")) + H.char_has_trait(H.u(ctx), "VAMPIRE_CARDIO_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_MOTION_ALARM")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BONUS_HP")) + H.char_has_trait(H.u(ctx), "VAMPIRE_STORE_MORE_BLOOD")) + H.char_has_trait(H.u(ctx), "VAMPIRE_INSTANT_BLEED")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BIG_STOMACH")) + H.char_has_trait(H.u(ctx), "VAMPIRE_DETECT_VAMPIRES")) + H.char_has_trait(H.u(ctx), "DHAMPIR_REDUCED_PAIN")) + H.char_has_trait(H.u(ctx), "DHAMPIR_MEND_WOUNDS_FASTER")) + H.char_has_trait(H.u(ctx), "DHAMPIR_AVOID_EAT_SLEEP_DRINK"))
end
end

if H._jm_vampire_total_tier_two_traits == nil then
H._jm_vampire_total_tier_two_traits = function(ctx)
    return (((((((((((((((((H.char_has_trait(H.u(ctx), "BLOODHEAL") + H.char_has_trait(H.u(ctx), "COAGULANTWEAVE")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_DODGE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_FEAR_GAZE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_WALK_ON_WALLS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS")) + H.char_has_trait(H.u(ctx), "VAMPIRIC_STEALTH_BONUS")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SEE_HEAT")) + H.char_has_trait(H.u(ctx), "VAMPIRE_FEIGN_DEATH")) + H.char_has_trait(H.u(ctx), "VAMPIRE_BLOOD_TEMPORARY_BOOST")) + H.char_has_trait(H.u(ctx), "EYEGLEAM_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SEE_THROUGH_NIGHT_EYES")) + H.char_has_trait(H.u(ctx), "BLOOD_FUN_UPGRADE")) + H.char_has_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE_UPGRADE")) + H.char_has_trait(H.u(ctx), "DHAMPIR_FANGS")) + H.char_has_trait(H.u(ctx), "DHAMPIR_SLOWFALL")) + H.char_has_trait(H.u(ctx), "DHAMPIR_RESIST_DISEASE_POISON_INFECTION")) + H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION"))
end
end
