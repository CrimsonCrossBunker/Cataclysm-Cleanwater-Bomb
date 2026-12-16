local ccb = require("ccb")
local services = ccb.services
local H = require("spell_math.helpers")
local char_stat = H.char_stat
local char_speed = H.char_speed
local char_skill = H.char_skill
local char_spell_level = H.char_spell_level
local get_actor_var_num = H.get_actor_var_num
local jmath_lucid_dreaming_proficiency_modifier = H.jmath_lucid_dreaming_proficiency_modifier
local jmath_eater_level = H.jmath_eater_level
local jmath_dreamer_level = H.jmath_dreamer_level
local jmath_scaling_factor = H.jmath_scaling_factor
local jmath_vampire_total_tier_one_traits = H.jmath_vampire_total_tier_one_traits
local jmath_vampire_total_tier_two_traits = H.jmath_vampire_total_tier_two_traits
local jmath_vampire_total_tier_three_traits = H.jmath_vampire_total_tier_three_traits
local jmath_vampire_total_tier_four_traits = H.jmath_vampire_total_tier_four_traits
local jmath_xedra_chron_spell_calc = H.jmath_xedra_chron_spell_calc
local jmath_xedra_chronomancer_level = H.jmath_xedra_chronomancer_level

ccb.runtime.handler("wave14a_xedra_evolved_stat_1", function(payload)
    return ((char_spell_level(payload.speaker, "dream_mana_gain") * 4) * jmath_lucid_dreaming_proficiency_modifier(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_2", function(payload)
    return ((char_spell_level(payload.speaker, "dream_mana_gain") * 7) * jmath_lucid_dreaming_proficiency_modifier(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_3", function(payload)
    return math.max(jmath_eater_level(payload, 1), jmath_dreamer_level(payload, 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_4", function(payload)
    return ((char_spell_level(payload.speaker, "dream_mana_gain") * 2) * jmath_lucid_dreaming_proficiency_modifier(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_5", function(payload)
    return ((char_spell_level(payload.speaker, "dream_mana_gain") * 5) * jmath_lucid_dreaming_proficiency_modifier(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_6", function(payload)
    return math.max(math.max(jmath_eater_level(payload, 1), jmath_dreamer_level(payload, 1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_206", function(payload)
    return (((char_spell_level(payload.speaker, "arvore_overgrowth_spell") * services.random.native_float(0.8, 1.2)) + services.random.native_float(1.5, 4)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_207", function(payload)
    return get_actor_var_num(payload.speaker, "latest_arvore_embrace_of_verdant_mother_damage")
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_208", function(payload)
    return get_actor_var_num(payload.speaker, "latest_arvore_embrace_of_verdant_mother_aoe")
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_209", function(payload)
    return (get_actor_var_num(payload.speaker, "latest_arvore_embrace_of_verdant_mother_damage") * (-1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_210", function(payload)
    return (services.random.native_float(0.75, 1.25) * ((((50 + (jmath_vampire_total_tier_one_traits(payload) * 5)) + (jmath_vampire_total_tier_two_traits(payload) * 12)) + (jmath_vampire_total_tier_three_traits(payload) * 20)) + (jmath_vampire_total_tier_three_traits(payload) * 35)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_211", function(payload)
    return (services.random.native_float(0.75, 1.25) * ((((6000 + (jmath_vampire_total_tier_one_traits(payload) * 1000)) + (jmath_vampire_total_tier_two_traits(payload) * 1800)) + (jmath_vampire_total_tier_three_traits(payload) * 2700)) + (jmath_vampire_total_tier_three_traits(payload) * 4500)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_212", function(payload)
    return (services.random.native_float(0.75, 1.25) * ((((20 + (jmath_vampire_total_tier_one_traits(payload) * 4)) + (jmath_vampire_total_tier_two_traits(payload) * 10)) + (jmath_vampire_total_tier_three_traits(payload) * 16)) + (jmath_vampire_total_tier_four_traits(payload) * 30)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_213", function(payload)
    return (services.random.native_float(0.75, 1.25) * ((((2500 + (jmath_vampire_total_tier_one_traits(payload) * 400)) + (jmath_vampire_total_tier_two_traits(payload) * 800)) + (jmath_vampire_total_tier_three_traits(payload) * 1150)) + (jmath_vampire_total_tier_four_traits(payload) * 2050)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_214", function(payload)
    return ((1500 / char_speed(payload.speaker)) * 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_215", function(payload)
    return ((2500 / char_speed(payload.speaker)) * 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_390", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_freeze_target"), 2, 1), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_391", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_freeze_target"), 60000, 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_392", function(payload)
    return jmath_xedra_chronomancer_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_393", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_normalize_time"), 2, 1), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_394", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_entropic_burst"), 2, 1), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_395", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_entropic_burst"), 0.5, 1), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_396", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_entropic_burst"), 1, 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_397", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_entropic_burst"), 50, 200)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_398", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_bubble"), 2, 1), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_399", function(payload)
    return math.min(jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_bubble"), 0.5, 1), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_400", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_bubble"), 60000, 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_401", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_loop"), 3000, 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_402", function(payload)
    return jmath_xedra_chron_spell_calc(payload, char_spell_level(payload.speaker, "xedra_chronomancer_time_stop"), 200, 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_403", function(payload)
    return jmath_dreamer_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_404", function(payload)
    return (char_spell_level(payload.speaker, "xedra_dreamer_time_bubble") * 60000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_405", function(payload)
    return jmath_eater_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_406", function(payload)
    return ((char_skill(payload.speaker, "deduction") + char_skill(payload.speaker, "throw")) * 4)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_407", function(payload)
    return ((char_skill(payload.speaker, "deduction") + char_skill(payload.speaker, "throw")) * 7)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_408", function(payload)
    return (char_skill(payload.speaker, "deduction") + char_skill(payload.speaker, "throw"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_422", function(payload)
    return (0.3 * get_actor_var_num(payload.speaker, "has_arvore_jagged_claw_out"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_423", function(payload)
    return (800 * get_actor_var_num(payload.speaker, "has_arvore_jagged_claw_out"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_424", function(payload)
    return (2000 * get_actor_var_num(payload.speaker, "has_arvore_jagged_claw_out"))
end)
