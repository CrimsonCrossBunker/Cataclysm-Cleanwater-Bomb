local ccb = require("ccb")
local H = require("spell_math.helpers")
local char_stat = H.char_stat
local char_skill = H.char_skill
local char_has_trait = H.char_has_trait
local char_sum_traits_cat = H.char_sum_traits_cat
local char_vitamin = H.char_vitamin
local creature_effect_intensity = H.creature_effect_intensity
local creature_has_effect = H.creature_has_effect
local creature_on_terrain_flag = H.creature_on_terrain_flag
local creature_on_terrain = H.creature_on_terrain
local jmath_vampire_total_tier_one_traits = H.jmath_vampire_total_tier_one_traits
local jmath_vampire_total_tier_two_traits = H.jmath_vampire_total_tier_two_traits
local jmath_vampire_total_tier_three_traits = H.jmath_vampire_total_tier_three_traits
local jmath_bloodthorn_druid_traits_sum = H.jmath_bloodthorn_druid_traits_sum
local jmath_lilin_has_ruach_efficiency = H.jmath_lilin_has_ruach_efficiency
local jmath_vampire_total_tier_one_traits_plus_potency = H.jmath_vampire_total_tier_one_traits_plus_potency
local jmath_vampire_total_tier_four_traits_plus_potence = H.jmath_vampire_total_tier_four_traits_plus_potence
local jmath_vampire_total_tier_five_traits_plus_cauldron = H.jmath_vampire_total_tier_five_traits_plus_cauldron
local jmath_werewolf_tier_four_traits = H.jmath_werewolf_tier_four_traits
local jmath_werewolf_tier_five_traits = H.jmath_werewolf_tier_five_traits
local jmath_werewolf_tier_one_traits = H.jmath_werewolf_tier_one_traits
local jmath_werewolf_tier_two_traits = H.jmath_werewolf_tier_two_traits
local jmath_werewolf_tier_three_traits = H.jmath_werewolf_tier_three_traits

ccb.runtime.handler("wave14a_xedra_evolved_stat_216", function(payload)
    return ((5 + (2 * jmath_bloodthorn_druid_traits_sum(payload))) + (0.8 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_217", function(payload)
    return ((20 + (3.5 * jmath_bloodthorn_druid_traits_sum(payload))) + (1.8 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_218", function(payload)
    return ((0 + (0.2 * jmath_bloodthorn_druid_traits_sum(payload))) + (0.05 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_219", function(payload)
    return math.max((350 - (jmath_bloodthorn_druid_traits_sum(payload) * 6)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_3", function(payload)
    return (creature_has_effect(payload.interlocutor, "effect_hungry_roots") or creature_on_terrain(payload.interlocutor, "t_grass_long") or creature_on_terrain(payload.interlocutor, "t_grass_tall") or creature_on_terrain_flag(payload.interlocutor, "YOUNG") or creature_on_terrain_flag(payload.interlocutor, "SHRUB"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_220", function(payload)
    return (((51657 + (3651 * jmath_bloodthorn_druid_traits_sum(payload))) + (2015 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL"))) + (char_skill(payload.speaker, "deduction") * 1285))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_221", function(payload)
    return (((109395 + (9815 * jmath_bloodthorn_druid_traits_sum(payload))) + (4851 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL"))) + (char_skill(payload.speaker, "deduction") * 2795))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_222", function(payload)
    return math.max((450 - (jmath_bloodthorn_druid_traits_sum(payload) * 10)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_4", function(payload)
    return (creature_on_terrain_flag(payload.speaker, "DIGGABLE") or creature_on_terrain_flag(payload.speaker, "YOUNG") or creature_on_terrain_flag(payload.speaker, "SHRUB"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_223", function(payload)
    return (((23571 + (1905 * jmath_bloodthorn_druid_traits_sum(payload))) + (851 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL"))) + (char_skill(payload.speaker, "deduction") * 1315))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_224", function(payload)
    return (((79552 + (6812 * jmath_bloodthorn_druid_traits_sum(payload))) + (2904 * char_sum_traits_cat(payload.speaker, "ARVORE_ALCHEMY", "ALL"))) + (char_skill(payload.speaker, "deduction") * 3795))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_225", function(payload)
    return math.max((700 - (jmath_bloodthorn_druid_traits_sum(payload) * 20)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_409", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") / 600) + 4)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_410", function(payload)
    return (1000 + (((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 8) * ((char_has_trait(payload.speaker, "LILIN_LIMB_SCORE_BONUSES_AT_NIGHT") * 0.5) + 1)) * ((char_has_trait(payload.speaker, "LILIN_NIGHT_VISION") * 0.3) + 1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_411", function(payload)
    return (5000 + (((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 19) * ((char_has_trait(payload.speaker, "LILIN_LIMB_SCORE_BONUSES_AT_NIGHT") * 0.5) + 1)) * ((char_has_trait(payload.speaker, "LILIN_NIGHT_VISION") * 0.3) + 1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_412", function(payload)
    return (60 * jmath_lilin_has_ruach_efficiency(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_413", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") / 500) + 6)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_414", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 500) * (char_has_trait(payload.speaker, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_415", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 1200) * (char_has_trait(payload.speaker, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_416", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 2400) * (char_has_trait(payload.speaker, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_417", function(payload)
    return ((char_vitamin(payload.speaker, "lilin_ruach_vitamin") * 5100) * (char_has_trait(payload.speaker, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_418", function(payload)
    return (240 * jmath_lilin_has_ruach_efficiency(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_419", function(payload)
    return (((((1500 + (char_has_trait(payload.speaker, "THRESH_LILIN") * 1500)) + (char_vitamin(payload.speaker, "lilin_ruach_vitamin") / 0.24)) * ((creature_effect_intensity(payload.speaker, "effect_lilin_attribute_bonuses") > 0) and (1.25) or (1))) * ((creature_effect_intensity(payload.speaker, "effect_lilin_limb_score_bonuses_at_night") > 0) and (1.25) or (1))) * 0.7)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_420", function(payload)
    return (((((1500 + (char_has_trait(payload.speaker, "THRESH_LILIN") * 1500)) + (char_vitamin(payload.speaker, "lilin_ruach_vitamin") / 0.24)) * ((creature_effect_intensity(payload.speaker, "effect_lilin_attribute_bonuses") > 0) and (1.25) or (1))) * ((creature_effect_intensity(payload.speaker, "effect_lilin_limb_score_bonuses_at_night") > 0) and (1.25) or (1))) * 1.3)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_421", function(payload)
    return (360 * jmath_lilin_has_ruach_efficiency(payload))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_425", function(payload)
    return (math.min((((((1500 + (jmath_vampire_total_tier_one_traits_plus_potency(payload) * 200)) + (jmath_vampire_total_tier_two_traits(payload) * 450)) + (jmath_vampire_total_tier_three_traits(payload) * 900)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 1500)) + (jmath_vampire_total_tier_five_traits_plus_cauldron(payload) * 2000)), 15000) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_426", function(payload)
    return (math.min((((((1500 + (jmath_vampire_total_tier_one_traits_plus_potency(payload) * 200)) + (jmath_vampire_total_tier_two_traits(payload) * 450)) + (jmath_vampire_total_tier_three_traits(payload) * 900)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 1500)) + (jmath_vampire_total_tier_five_traits_plus_cauldron(payload) * 2000)), 15000) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_12", function(payload)
    return (char_vitamin(payload.speaker, "human_blood_vitamin") > (-500))
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_13", function(payload)
    return (char_has_trait(payload.speaker, "VAMPIRE_CARDIO_BONUS_REFINEMENT_STAMINAFORBLOOD") == 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_427", function(payload)
    return math.min(((((jmath_vampire_total_tier_one_traits_plus_potency(payload) + (jmath_vampire_total_tier_two_traits(payload) * 2)) + (jmath_vampire_total_tier_three_traits(payload) * 3)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 4)) + (jmath_vampire_total_tier_five_traits_plus_cauldron(payload) * 5)), 35)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_428", function(payload)
    return (math.min((((((150 + (jmath_vampire_total_tier_one_traits_plus_potency(payload) * 20)) + (jmath_vampire_total_tier_two_traits(payload) * 45)) + (jmath_vampire_total_tier_three_traits(payload) * 90)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 150)) + (jmath_vampire_total_tier_five_traits_plus_cauldron(payload) * 200)), 1500) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_429", function(payload)
    return (math.min((((((150 + (jmath_vampire_total_tier_one_traits_plus_potency(payload) * 20)) + (jmath_vampire_total_tier_two_traits(payload) * 45)) + (jmath_vampire_total_tier_three_traits(payload) * 90)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 150)) + (jmath_vampire_total_tier_five_traits_plus_cauldron(payload) * 200)), 1500) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_430", function(payload)
    return (((((50 + (jmath_vampire_total_tier_one_traits(payload) * 5)) + (jmath_vampire_total_tier_two_traits(payload) * 12)) + (jmath_vampire_total_tier_three_traits(payload) * 20)) + (jmath_vampire_total_tier_three_traits(payload) * 35)) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_431", function(payload)
    return (((((50 + (jmath_vampire_total_tier_one_traits(payload) * 5)) + (jmath_vampire_total_tier_two_traits(payload) * 12)) + (jmath_vampire_total_tier_three_traits(payload) * 20)) + (jmath_vampire_total_tier_three_traits(payload) * 35)) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_432", function(payload)
    return math.min(((((3 + (jmath_vampire_total_tier_one_traits(payload) * 0.2)) + (jmath_vampire_total_tier_two_traits(payload) * 0.33)) + (jmath_vampire_total_tier_three_traits(payload) * 0.5)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 0.75)), 12)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_433", function(payload)
    return (((((6000 + (jmath_vampire_total_tier_one_traits(payload) * 1000)) + (jmath_vampire_total_tier_two_traits(payload) * 1800)) + (jmath_vampire_total_tier_three_traits(payload) * 2700)) + (jmath_vampire_total_tier_three_traits(payload) * 4500)) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_434", function(payload)
    return (((((6000 + (jmath_vampire_total_tier_one_traits(payload) * 1000)) + (jmath_vampire_total_tier_two_traits(payload) * 1800)) + (jmath_vampire_total_tier_three_traits(payload) * 2700)) + (jmath_vampire_total_tier_three_traits(payload) * 4500)) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_435", function(payload)
    return math.min((((((1 + (jmath_vampire_total_tier_one_traits(payload) * 0.075)) + (jmath_vampire_total_tier_two_traits(payload) * 0.12)) + (jmath_vampire_total_tier_three_traits(payload) * 0.25)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 0.5)) * 0.75), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_436", function(payload)
    return math.min((((((1 + (jmath_vampire_total_tier_one_traits(payload) * 0.075)) + (jmath_vampire_total_tier_two_traits(payload) * 0.12)) + (jmath_vampire_total_tier_three_traits(payload) * 0.25)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 0.5)) * 1.25), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_437", function(payload)
    return (((((18000 + (jmath_vampire_total_tier_one_traits(payload) * 2500)) + (jmath_vampire_total_tier_two_traits(payload) * 3600)) + (jmath_vampire_total_tier_three_traits(payload) * 4900)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 7700)) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_438", function(payload)
    return (((((18000 + (jmath_vampire_total_tier_one_traits(payload) * 2500)) + (jmath_vampire_total_tier_two_traits(payload) * 3600)) + (jmath_vampire_total_tier_three_traits(payload) * 4900)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 7700)) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_439", function(payload)
    return (((((20 + (jmath_vampire_total_tier_one_traits(payload) * 4)) + (jmath_vampire_total_tier_two_traits(payload) * 10)) + (jmath_vampire_total_tier_three_traits(payload) * 16)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 30)) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_440", function(payload)
    return (((((20 + (jmath_vampire_total_tier_one_traits(payload) * 4)) + (jmath_vampire_total_tier_two_traits(payload) * 10)) + (jmath_vampire_total_tier_three_traits(payload) * 16)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 30)) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_441", function(payload)
    return (((((2500 + (jmath_vampire_total_tier_one_traits(payload) * 400)) + (jmath_vampire_total_tier_two_traits(payload) * 800)) + (jmath_vampire_total_tier_three_traits(payload) * 1150)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 2050)) * 0.75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_442", function(payload)
    return (((((2500 + (jmath_vampire_total_tier_one_traits(payload) * 400)) + (jmath_vampire_total_tier_two_traits(payload) * 800)) + (jmath_vampire_total_tier_three_traits(payload) * 1150)) + (jmath_vampire_total_tier_four_traits_plus_potence(payload) * 2050)) * 1.25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_443", function(payload)
    return (15 + math.min(((jmath_werewolf_tier_four_traits(payload) * 1) + (jmath_werewolf_tier_five_traits(payload) * 2)), 20))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_444", function(payload)
    return (((((3700 + (jmath_werewolf_tier_one_traits(payload) * 150)) + (jmath_werewolf_tier_two_traits(payload) * 310)) + (jmath_werewolf_tier_three_traits(payload) * 625)) + (jmath_werewolf_tier_four_traits(payload) * 1201)) + (jmath_werewolf_tier_five_traits(payload) * 1680))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_445", function(payload)
    return (((((10810 + (jmath_werewolf_tier_one_traits(payload) * 295)) + (jmath_werewolf_tier_two_traits(payload) * 615)) + (jmath_werewolf_tier_three_traits(payload) * 1181)) + (jmath_werewolf_tier_four_traits(payload) * 1925)) + (jmath_werewolf_tier_five_traits(payload) * 2545))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_446", function(payload)
    return (((((char_stat(payload.speaker, "strength") + (jmath_werewolf_tier_two_traits(payload) * 0.1)) + (jmath_werewolf_tier_three_traits(payload) * 0.2)) + (jmath_werewolf_tier_four_traits(payload) * 0.3)) + (jmath_werewolf_tier_five_traits(payload) * 0.4)) * 2)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_447", function(payload)
    return (((((char_stat(payload.speaker, "strength") + (jmath_werewolf_tier_two_traits(payload) * 0.1)) + (jmath_werewolf_tier_three_traits(payload) * 0.2)) + (jmath_werewolf_tier_four_traits(payload) * 0.3)) + (jmath_werewolf_tier_five_traits(payload) * 0.4)) * 4)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_448", function(payload)
    return (math.min((((3 + (jmath_werewolf_tier_three_traits(payload) * 0.1)) + (jmath_werewolf_tier_four_traits(payload) * 0.25)) + (jmath_werewolf_tier_five_traits(payload) * 0.4)), 8) * (1 + (char_has_trait(payload.speaker, "VAMPIRE_WOLF_FORM") * 0.5)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_449", function(payload)
    return (math.min((((3 + (jmath_werewolf_tier_three_traits(payload) * 0.1)) + (jmath_werewolf_tier_four_traits(payload) * 0.25)) + (jmath_werewolf_tier_five_traits(payload) * 1.4)), 8) * (1 + (char_has_trait(payload.speaker, "VAMPIRE_WOLF_FORM") * 0.5)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_450", function(payload)
    return math.min((((((1050 + (jmath_werewolf_tier_one_traits(payload) * 45)) + (jmath_werewolf_tier_two_traits(payload) * 75)) + (jmath_werewolf_tier_three_traits(payload) * 135)) + (jmath_werewolf_tier_four_traits(payload) * 195)) + (jmath_werewolf_tier_five_traits(payload) * 200)), 12000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_451", function(payload)
    return math.min((((((1905 + (jmath_werewolf_tier_one_traits(payload) * 75)) + (jmath_werewolf_tier_two_traits(payload) * 100)) + (jmath_werewolf_tier_three_traits(payload) * 185)) + (jmath_werewolf_tier_four_traits(payload) * 235)) + (jmath_werewolf_tier_five_traits(payload) * 300)), 30000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_14", function(payload)
    return (not creature_has_effect(payload.speaker, "effect_xe_werewolf_summon_shadow_pack_limiter"))
end)
