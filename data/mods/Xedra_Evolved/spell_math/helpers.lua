local ccb = require("ccb")
local services = ccb.services

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok then
        return nil
    end
    return gid
end

local function char_stat(actor, field)
    if not actor then
        return 0
    end
    local r = services.characters.snapshot(actor)
    if not r.ok then
        return 0
    end
    return r.value.stats[field] or 0
end

local function char_speed(actor)
    if not actor then
        return 0
    end
    local r = services.characters.snapshot(actor)
    if not r.ok then
        return 0
    end
    return r.value.movement.speed or 0
end

local function char_skill(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

local function char_spell_level(actor, spell_id)
    if not actor then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

local function char_spell_count(actor, school_id)
    if not actor then
        return 0
    end
    local gid = nil
    if school_id and school_id ~= "" then
        gid = safe_id("mutation", school_id)
        if not gid then
            return 0
        end
    end
    local r = services.spells.count(actor, gid)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

local function char_has_trait(actor, trait_id)
    if not actor then
        return 0
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    if not r.ok or not r.value then
        return 0
    end
    return 1
end

local function char_sum_traits_cat(actor, category_id, count_type)
    if not actor then
        return 0
    end
    local gid = safe_id("mutation_category", category_id)
    if not gid then
        return 0
    end
    local r = services.mutations.category_count(actor, gid, count_type or "ALL", true)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

local function char_vitamin(actor, vitamin_id)
    if not actor then
        return 0
    end
    local gid = safe_id("vitamin", vitamin_id)
    if not gid then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

local function creature_effect_intensity(actor, effect_id, body_part)
    if not actor then
        return -1
    end
    local gid = safe_id("effect", effect_id)
    if not gid then
        return -1
    end
    local r
    if body_part then
        local bp_gid = safe_id("body_part", body_part)
        if not bp_gid then
            return -1
        end
        r = services.effects.exact_intensity(actor, gid, bp_gid)
    else
        r = services.effects.exact_intensity(actor, gid)
    end
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

local function creature_has_effect(actor, effect_id, body_part)
    if not actor then
        return false
    end
    local gid = safe_id("effect", effect_id)
    if not gid then
        return false
    end
    local r
    if body_part then
        local bp_gid = safe_id("body_part", body_part)
        if not bp_gid then
            return false
        end
        r = services.effects.has(actor, gid, bp_gid)
    else
        r = services.effects.has(actor, gid)
    end
    return r.ok and r.value == true
end

local function char_proficiency_pct(actor, prof_id)
    if not actor then
        return 0
    end
    local gid = safe_id("proficiency", prof_id)
    if not gid then
        return 0
    end
    local r = services.proficiencies.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    return (r.value.practice or 0) * 100
end

local function get_actor_var_num(actor, key)
    if not actor then
        return 0
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return 0
    end
    return r.value.value
end

local function get_global_var_num(key)
    local r = services.variables.get_global_number(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return 0
    end
    return r.value.value
end

local MOON_PHASE_INDEX = {
    new = 0,
    waxing_crescent = 1,
    waxing_half = 2,
    waxing_gibbous = 3,
    full = 4,
    waning_gibbous = 5,
    waning_half = 6,
    waning_crescent = 7,
}
local function current_moon_phase_index()
    return MOON_PHASE_INDEX[services.time.now():moon_phase()] or 0
end

local function weather_temp_kelvin()
    return (services.weather_snapshot().temperature_c or 0) + 273.15
end

local function creature_is_outside(actor)
    if not actor then
        return false
    end
    local r = services.creatures.snapshot(actor)
    return r.ok and r.value.outside == true
end

local function creature_has_species(actor, species_id)
    if not actor then
        return false
    end
    local gid = safe_id("species", species_id)
    if not gid then
        return false
    end
    local r = services.creatures.has_species(actor, gid)
    return r.ok and r.value == true
end

local function char_has_item(actor, item_id)
    if not actor then
        return false
    end
    local gid = safe_id("item", item_id)
    if not gid then
        return false
    end
    local r = services.inventory.has_type(actor, gid)
    return r.ok and r.value == true
end

local function creature_on_terrain_flag(actor, flag_id)
    if not actor then
        return false
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok then
        return false
    end
    return services.gameplay.environment.terrain_has_flag(r.value.position, flag_id)
end

local function creature_on_terrain(actor, ter_id)
    if not actor then
        return false
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok then
        return false
    end
    return services.gameplay.environment.terrain_id(r.value.position) == ter_id
end

local function jmath_lucid_dreaming_proficiency_modifier(payload)
    return (1 + ((char_proficiency_pct(payload.speaker, "prof_lucid_dreaming") / 1000) * 3))
end

local function jmath_eater_level(payload, _0)
    return ((char_stat(payload.speaker, "strength") + char_stat(payload.speaker, "dexterity")) * _0)
end

local function jmath_dreamer_level(payload, _0)
    return ((char_stat(payload.speaker, "intelligence") + char_stat(payload.speaker, "perception")) * _0)
end

local function jmath_scaling_factor(payload, _0)
    return ((_0 + 10) / 20)
end

local function jmath_paraclesian_post_threshold_doubler(payload, _0)
    return (_0 + (1 * (((((char_has_trait(payload.speaker, "THRESH_ARVORE") + char_has_trait(payload.speaker, "THRESH_IERDE")) + char_has_trait(payload.speaker, "THRESH_HOMULLUS")) + char_has_trait(payload.speaker, "THRESH_SALAMANDER")) + char_has_trait(payload.speaker, "THRESH_SYLPH")) + char_has_trait(payload.speaker, "THRESH_UNDINE"))))
end

local function jmath_int_to_level(payload, _0)
    return ((char_stat(payload.speaker, "intelligence") * 1.5) * _0)
end

local function jmath_str_to_level(payload, _0)
    return ((char_stat(payload.speaker, "strength") * 1.5) * _0)
end

local function jmath_per_to_level(payload, _0)
    return ((char_stat(payload.speaker, "perception") * 1.5) * _0)
end

local function jmath_dex_to_level(payload, _0)
    return ((char_stat(payload.speaker, "dexterity") * 1.5) * _0)
end

local function jmath_vampire_total_tier_one_traits(payload)
    return ((((((((((char_has_trait(payload.speaker, "EYEGLEAM") + char_has_trait(payload.speaker, "BLOOD_FUN")) + char_has_trait(payload.speaker, "STAMINAFORBLOOD")) + char_has_trait(payload.speaker, "COMMUNE_NIGHT")) + char_has_trait(payload.speaker, "VAMPIRIC_STRENGTH")) + char_has_trait(payload.speaker, "VAMPIRIC_RESILIENCE")) + char_has_trait(payload.speaker, "VAMPIRE_HEIGHTENED_SENSES")) + char_has_trait(payload.speaker, "VAMPIRE_HEALTH_BONUS")) + char_has_trait(payload.speaker, "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT")) + char_has_trait(payload.speaker, "VAMPIRE_SILENT_MOVE")) + char_has_trait(payload.speaker, "DHAMPIR_REDUCED_COLD_TEMPS"))
end

local function jmath_vampire_total_tier_two_traits(payload)
    return (((((((((((((((((char_has_trait(payload.speaker, "BLOODHEAL") + char_has_trait(payload.speaker, "COAGULANTWEAVE")) + char_has_trait(payload.speaker, "VAMPIRIC_DODGE")) + char_has_trait(payload.speaker, "VAMPIRE_FEAR_GAZE")) + char_has_trait(payload.speaker, "VAMPIRE_WALK_ON_WALLS")) + char_has_trait(payload.speaker, "VAMPIRE_BEAST_CLAWS")) + char_has_trait(payload.speaker, "VAMPIRIC_STEALTH_BONUS")) + char_has_trait(payload.speaker, "VAMPIRE_SEE_HEAT")) + char_has_trait(payload.speaker, "VAMPIRE_FEIGN_DEATH")) + char_has_trait(payload.speaker, "VAMPIRE_BLOOD_TEMPORARY_BOOST")) + char_has_trait(payload.speaker, "EYEGLEAM_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_SEE_THROUGH_NIGHT_EYES")) + char_has_trait(payload.speaker, "BLOOD_FUN_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_SILENT_MOVE_UPGRADE")) + char_has_trait(payload.speaker, "DHAMPIR_FANGS")) + char_has_trait(payload.speaker, "DHAMPIR_SLOWFALL")) + char_has_trait(payload.speaker, "DHAMPIR_RESIST_DISEASE_POISON_INFECTION")) + char_has_trait(payload.speaker, "DHAMPIR_BLACKEN_SOUL_ARION"))
end

local function jmath_vampire_total_tier_three_traits(payload)
    return ((((((((((((((char_has_trait(payload.speaker, "BLOODHASTE") + char_has_trait(payload.speaker, "HYPNOTIC_GAZE")) + char_has_trait(payload.speaker, "MAGICFORBLOOD")) + char_has_trait(payload.speaker, "VAMPIRE_COMMAND_BEAST")) + char_has_trait(payload.speaker, "VAMPIRE_EARTH_SLUMBER")) + char_has_trait(payload.speaker, "VAMPIRE_CARDIO_BONUS")) + char_has_trait(payload.speaker, "VAMPIRE_MOTION_ALARM")) + char_has_trait(payload.speaker, "VAMPIRE_BONUS_HP")) + char_has_trait(payload.speaker, "VAMPIRE_STORE_MORE_BLOOD")) + char_has_trait(payload.speaker, "VAMPIRE_INSTANT_BLEED")) + char_has_trait(payload.speaker, "VAMPIRE_BIG_STOMACH")) + char_has_trait(payload.speaker, "VAMPIRE_DETECT_VAMPIRES")) + char_has_trait(payload.speaker, "DHAMPIR_REDUCED_PAIN")) + char_has_trait(payload.speaker, "DHAMPIR_MEND_WOUNDS_FASTER")) + char_has_trait(payload.speaker, "DHAMPIR_AVOID_EAT_SLEEP_DRINK"))
end

local function jmath_vampire_total_tier_four_traits(payload)
    return ((((((((((((char_has_trait(payload.speaker, "TRUE_VAMPIRE_POWER") + char_has_trait(payload.speaker, "VAMPIRE_TORPOR")) + char_has_trait(payload.speaker, "VAMPIRE_DOMINATE")) + char_has_trait(payload.speaker, "VAMPIRE_NO_BREATHE")) + char_has_trait(payload.speaker, "VAMPIRE_NO_ILLNESS")) + char_has_trait(payload.speaker, "VAMPIRE_BAT_FORM")) + char_has_trait(payload.speaker, "VAMPIRE_WOLF_FORM")) + char_has_trait(payload.speaker, "VAMPIRE_MIST_FORM")) + char_has_trait(payload.speaker, "VAMPIRE_STORE_MORE_BLOOD_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_INVISIBLE_IN_DARK")) + char_has_trait(payload.speaker, "VAMPIRE_NO_ILLNESS_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_FORM_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_BLOOD_FOR_POTENCY"))
end

local function jmath_bloodthorn_druid_traits_sum(payload)
    return (((((((((((char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_REGAIN_BLOOD")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_BONUS_MANA_REGEN")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_PREVENT_VAMPIRISM")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_STOP_BLEEDING")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_WHIP_TARGETS_IN_NATURE")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_REDUCED_PAIN_PENALTIES")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_SUMMON_THORNHOUND")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_SLOWER_BLEEDING")) + char_has_trait(payload.speaker, "BLOODTHORNE_DRUID_CREATE_THORN_PRISON"))
end

local function jmath_xedra_chron_spell_calc(payload, _0, _1, _2)
    return (((_0 * _1) + _2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end

local function jmath_xedra_chronomancer_level(payload, _0)
    return ((2 * char_stat(payload.speaker, "intelligence")) * _0)
end

local function jmath_lilin_has_ruach_efficiency(payload)
    return (1 - math.min((((char_has_trait(payload.speaker, "LILIN_RUACH_EFFICIENCY") * 0.15) + (char_has_trait(payload.speaker, "LILIN_RUACH_EFFICIENCY_UPGRADE") * 0.15)) + (char_has_trait(payload.speaker, "LILIN_RUACH_EFFICIENCY_UPGRADE") * math.max(((char_vitamin(payload.speaker, "lilin_ruach_vitamin") - 3500) / 12000), 0))), 0.33))
end

local function jmath_vampire_total_tier_one_traits_plus_potency(payload)
    return (jmath_vampire_total_tier_one_traits(payload) + creature_effect_intensity(payload.speaker, "effect_player_anathema_potency_boost"))
end

local function jmath_vampire_total_tier_four_traits_plus_potence(payload)
    return (jmath_vampire_total_tier_four_traits(payload) + (char_has_trait(payload.speaker, "TRUE_VAMPIRE_POWER") * 5))
end

local function jmath_vampire_total_tier_five_traits(payload)
    return ((((((((((char_has_trait(payload.speaker, "VAMPIRE_MASTER_MORTAL_MIND") + char_has_trait(payload.speaker, "VAMPIRE_DISTILLATE_INNER_BLOOD")) + char_has_trait(payload.speaker, "VAMPIRE_SHADOW_FORM")) + char_has_trait(payload.speaker, "VAMPIRE_LAST_BREATH_MIST")) + char_has_trait(payload.speaker, "VAMPIRE_IRON_MIND")) + char_has_trait(payload.speaker, "VAMPIRE_BLIND_THE_SUN")) + char_has_trait(payload.speaker, "VAMPIRE_HEAL_IN_DARK")) + char_has_trait(payload.speaker, "VAMPIRE_DRINK_VAMPIRE_BLOOD")) + char_has_trait(payload.speaker, "VAMPIRE_GAIN_BLOOD_GIFTS")) + char_has_trait(payload.speaker, "VAMPIRE_LAST_BREATH_MIST_UPGRADE")) + char_has_trait(payload.speaker, "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE"))
end

local function jmath_vampire_total_tier_five_traits_plus_cauldron(payload)
    return (jmath_vampire_total_tier_five_traits(payload) + (char_has_trait(payload.speaker, "VAMPIRE_BLOOD_FOR_POTENCY_REAL") * 10))
end

local function jmath_werewolf_tier_four_traits(payload)
    return ((char_has_trait(payload.speaker, "WEREWOLF_SUPER_FAST_REGENERATION") + char_has_trait(payload.speaker, "WEREWOLF_SUMMON_FOG")) + char_has_trait(payload.speaker, "WEREWOLF_MOON_ARMOR"))
end

local function jmath_werewolf_tier_five_traits(payload)
    return (((char_has_trait(payload.speaker, "WEREWOLF_TRANSFORM_INTO_PRIMAL_FORM") + char_has_trait(payload.speaker, "WEREWOLF_CLOSE_TEAR_IN_REALITY")) + char_has_trait(payload.speaker, "WEREWOLF_WALK_THROUGH_WALLS")) + char_has_trait(payload.speaker, "WEREWOLF_SUMMON_SHADOW_PACK"))
end

local function jmath_werewolf_tier_one_traits(payload)
    return (((((char_has_trait(payload.speaker, "WEREWOLF_SMELL_NEARBY_ENEMIES") + char_has_trait(payload.speaker, "WEREWOLF_NO_SCENT")) + char_has_trait(payload.speaker, "WEREWOLF_ILLUMINATE_TARGET")) + char_has_trait(payload.speaker, "WEREWOLF_FRIEND_TO_ANIMALS")) + char_has_trait(payload.speaker, "WEREWOLF_SMASH_TERRAIN")) + char_has_trait(payload.speaker, "WEREWOLF_CLIMB_IN_WOLF_FORM"))
end

local function jmath_werewolf_tier_two_traits(payload)
    return ((((char_has_trait(payload.speaker, "WEREWOLF_SENSE_SPIRITS_AND_ALIENS") + char_has_trait(payload.speaker, "WEREWOLF_STUN_MACHINE")) + char_has_trait(payload.speaker, "WEREWOLF_EXTRA_WEAKPOINT_HITS")) + char_has_trait(payload.speaker, "WEREWOLF_FAR_JUMP")) + char_has_trait(payload.speaker, "WEREWOLF_CAMOUFLAGE_COAT"))
end

local function jmath_werewolf_tier_three_traits(payload)
    return ((((char_has_trait(payload.speaker, "WEREWOLF_PARTIAL_SHIFT") + char_has_trait(payload.speaker, "WEREWOLF_SILVER_CLAWS")) + char_has_trait(payload.speaker, "WEREWOLF_MANA_BONUS_AFTER_KILL")) + char_has_trait(payload.speaker, "WEREWOLF_STRENGTH_BONUS")) + char_has_trait(payload.speaker, "WEREWOLF_BATTLE_FURY"))
end

return {
    safe_id = safe_id,
    char_stat = char_stat,
    char_speed = char_speed,
    char_skill = char_skill,
    char_spell_level = char_spell_level,
    char_spell_count = char_spell_count,
    char_has_trait = char_has_trait,
    char_sum_traits_cat = char_sum_traits_cat,
    char_vitamin = char_vitamin,
    creature_effect_intensity = creature_effect_intensity,
    creature_has_effect = creature_has_effect,
    char_proficiency_pct = char_proficiency_pct,
    get_actor_var_num = get_actor_var_num,
    get_global_var_num = get_global_var_num,
    current_moon_phase_index = current_moon_phase_index,
    weather_temp_kelvin = weather_temp_kelvin,
    creature_is_outside = creature_is_outside,
    creature_has_species = creature_has_species,
    char_has_item = char_has_item,
    creature_on_terrain_flag = creature_on_terrain_flag,
    creature_on_terrain = creature_on_terrain,
    jmath_lucid_dreaming_proficiency_modifier = jmath_lucid_dreaming_proficiency_modifier,
    jmath_eater_level = jmath_eater_level,
    jmath_dreamer_level = jmath_dreamer_level,
    jmath_scaling_factor = jmath_scaling_factor,
    jmath_paraclesian_post_threshold_doubler = jmath_paraclesian_post_threshold_doubler,
    jmath_int_to_level = jmath_int_to_level,
    jmath_str_to_level = jmath_str_to_level,
    jmath_per_to_level = jmath_per_to_level,
    jmath_dex_to_level = jmath_dex_to_level,
    jmath_vampire_total_tier_one_traits = jmath_vampire_total_tier_one_traits,
    jmath_vampire_total_tier_two_traits = jmath_vampire_total_tier_two_traits,
    jmath_vampire_total_tier_three_traits = jmath_vampire_total_tier_three_traits,
    jmath_vampire_total_tier_four_traits = jmath_vampire_total_tier_four_traits,
    jmath_bloodthorn_druid_traits_sum = jmath_bloodthorn_druid_traits_sum,
    jmath_xedra_chron_spell_calc = jmath_xedra_chron_spell_calc,
    jmath_xedra_chronomancer_level = jmath_xedra_chronomancer_level,
    jmath_lilin_has_ruach_efficiency = jmath_lilin_has_ruach_efficiency,
    jmath_vampire_total_tier_one_traits_plus_potency = jmath_vampire_total_tier_one_traits_plus_potency,
    jmath_vampire_total_tier_four_traits_plus_potence = jmath_vampire_total_tier_four_traits_plus_potence,
    jmath_vampire_total_tier_five_traits = jmath_vampire_total_tier_five_traits,
    jmath_vampire_total_tier_five_traits_plus_cauldron = jmath_vampire_total_tier_five_traits_plus_cauldron,
    jmath_werewolf_tier_four_traits = jmath_werewolf_tier_four_traits,
    jmath_werewolf_tier_five_traits = jmath_werewolf_tier_five_traits,
    jmath_werewolf_tier_one_traits = jmath_werewolf_tier_one_traits,
    jmath_werewolf_tier_two_traits = jmath_werewolf_tier_two_traits,
    jmath_werewolf_tier_three_traits = jmath_werewolf_tier_three_traits,
}
