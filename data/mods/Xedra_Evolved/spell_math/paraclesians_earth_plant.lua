local ccb = require("ccb")
local H = require("spell_math.helpers")
local char_stat = H.char_stat
local char_skill = H.char_skill
local char_spell_level = H.char_spell_level
local char_spell_count = H.char_spell_count
local get_actor_var_num = H.get_actor_var_num
local jmath_scaling_factor = H.jmath_scaling_factor
local jmath_paraclesian_post_threshold_doubler = H.jmath_paraclesian_post_threshold_doubler

ccb.runtime.handler("wave14a_xedra_evolved_stat_7", function(payload)
    return (char_stat(payload.speaker, "dexterity") / 2)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_8", function(payload)
    return (char_stat(payload.speaker, "dexterity") / 4)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_9", function(payload)
    return ((((-1) + (char_spell_count(payload.speaker, "ARVORE") * (-0.05))) + (char_skill(payload.speaker, "gramarye") * (-0.2))) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_10", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.45)) + (char_skill(payload.speaker, "gramarye") * 0.75)), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_11", function(payload)
    return (((18642 + (char_spell_count(payload.speaker, "ARVORE") * 8341)) + (char_skill(payload.speaker, "gramarye") * 20571)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_12", function(payload)
    return (((39821 + (char_spell_count(payload.speaker, "ARVORE") * 19531)) + (char_skill(payload.speaker, "gramarye") * 48531)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_13", function(payload)
    return math.max(((750 + (char_spell_count(payload.speaker, "ARVORE") * (-7.2))) + (char_skill(payload.speaker, "gramarye") * (-11.3))), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_14", function(payload)
    return (((char_spell_count(payload.speaker, "ARVORE") * 0.75) + (char_skill(payload.speaker, "gramarye") * 1.5)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_15", function(payload)
    return (((char_spell_count(payload.speaker, "ARVORE") * 2.5) + (char_skill(payload.speaker, "gramarye") * 4.5)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_16", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.2)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 8)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_17", function(payload)
    return math.min(((30 + (char_spell_count(payload.speaker, "ARVORE") * 0.35)) + (char_skill(payload.speaker, "gramarye") * 0.6)), 55)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_18", function(payload)
    return math.max(((450 + (char_spell_count(payload.speaker, "ARVORE") * (-2))) + (char_skill(payload.speaker, "gramarye") * (-4.8))), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_19", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "ARVORE") * (-0.6))) + (char_skill(payload.speaker, "gramarye") * (-1.4))), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_20", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.16)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 8)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_21", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.22)) + (char_skill(payload.speaker, "gramarye") * 0.4)), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_22", function(payload)
    return (((22845 + (char_spell_count(payload.speaker, "ARVORE") * 2548)) + (char_skill(payload.speaker, "gramarye") * 8165)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_23", function(payload)
    return (((49285 + (char_spell_count(payload.speaker, "ARVORE") * 5942)) + (char_skill(payload.speaker, "gramarye") * 14953)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_24", function(payload)
    return ((((42815 + (char_spell_count(payload.speaker, "ARVORE") * 5681)) + (char_skill(payload.speaker, "gramarye") * 11583)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))) * jmath_paraclesian_post_threshold_doubler(payload, 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_25", function(payload)
    return ((((88165 + (char_spell_count(payload.speaker, "ARVORE") * 18735)) + (char_skill(payload.speaker, "gramarye") * 34825)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))) * jmath_paraclesian_post_threshold_doubler(payload, 1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_26", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.41)) + (char_skill(payload.speaker, "gramarye") * 0.65)), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_27", function(payload)
    return math.min(((30 + (char_spell_count(payload.speaker, "ARVORE") * 1)) + (char_skill(payload.speaker, "gramarye") * 2.5)), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_28", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "ARVORE") * 0.78)) + (char_skill(payload.speaker, "gramarye") * 1.1)), 25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_29", function(payload)
    return (((10 + (char_spell_count(payload.speaker, "ARVORE") * 1.5)) + (char_skill(payload.speaker, "gramarye") * 2.1)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_30", function(payload)
    return (((15 + (char_spell_count(payload.speaker, "ARVORE") * 3.2)) + (char_skill(payload.speaker, "gramarye") * 4.8)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_31", function(payload)
    return math.min((((2 + (char_spell_count(payload.speaker, "ARVORE") * 0.65)) + (char_skill(payload.speaker, "gramarye") * 1.2)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 70)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_32", function(payload)
    return math.min((((0 + (char_spell_count(payload.speaker, "ARVORE") * 0.15)) + (char_skill(payload.speaker, "gramarye") * 0.4)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_33", function(payload)
    return math.min(((0.25 + (char_spell_count(payload.speaker, "ARVORE") * 0.05)) + (char_skill(payload.speaker, "gramarye") * 0.1)), 3)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_34", function(payload)
    return (((221 + (char_spell_count(payload.speaker, "ARVORE") * 152)) + (char_skill(payload.speaker, "gramarye") * 329)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_35", function(payload)
    return (((1085 + (char_spell_count(payload.speaker, "ARVORE") * 371)) + (char_skill(payload.speaker, "gramarye") * 685)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_36", function(payload)
    return math.max(((400 + (char_spell_count(payload.speaker, "ARVORE") * 6.1)) + (char_skill(payload.speaker, "gramarye") * (-8.5))), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_37", function(payload)
    return math.max(((200 + (char_spell_count(payload.speaker, "ARVORE") * 2.1)) + (char_skill(payload.speaker, "gramarye") * (-5.5))), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_38", function(payload)
    return math.min((((2 + (char_spell_count(payload.speaker, "ARVORE") * 0.3)) + (char_skill(payload.speaker, "gramarye") * 0.75)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_39", function(payload)
    return ((char_stat(payload.speaker, "dexterity") / 2) * (-1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_40", function(payload)
    return math.max(((1000 + (char_spell_count(payload.speaker, "ARVORE") * 10.4)) + (char_skill(payload.speaker, "gramarye") * (-22.8))), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_41", function(payload)
    return math.max(((6000 + (char_spell_count(payload.speaker, "ARVORE") * (-85.8))) + (char_skill(payload.speaker, "gramarye") * (-127.6))), 1500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_42", function(payload)
    return math.min((((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.15)) + (char_skill(payload.speaker, "gramarye") * 0.4)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_43", function(payload)
    return math.max(((4000 + (char_spell_count(payload.speaker, "ARVORE") * 83.4)) + (char_skill(payload.speaker, "gramarye") * (-143.1))), 2500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_44", function(payload)
    return math.max(((720000 + (char_spell_count(payload.speaker, "ARVORE") * (-2315))) + (char_skill(payload.speaker, "gramarye") * (-16103))), 360000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_45", function(payload)
    return math.max(((350 + (char_spell_count(payload.speaker, "ARVORE") * (-1.8))) + (char_skill(payload.speaker, "gramarye") * (-3))), 200)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_46", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "ARVORE") * (-1.1))) + (char_skill(payload.speaker, "gramarye") * (-1.5))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_47", function(payload)
    return math.max(((500 + (char_spell_count(payload.speaker, "ARVORE") * (-10.9))) + (char_skill(payload.speaker, "gramarye") * (-15.6))), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_48", function(payload)
    return math.max(((12000 + (char_spell_count(payload.speaker, "ARVORE") * (-305.1))) + (char_skill(payload.speaker, "gramarye") * (-561.8))), 1500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_49", function(payload)
    return math.min((((3 + (char_spell_count(payload.speaker, "ARVORE") * 0.45)) + (char_skill(payload.speaker, "gramarye") * 0.8)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence"))), 35)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_50", function(payload)
    return math.min((((2 + (char_spell_count(payload.speaker, "ARVORE") * 0.2)) + (char_skill(payload.speaker, "gramarye") * 0.45)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence"))), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_51", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "ARVORE") * (-2.8))) + (char_skill(payload.speaker, "gramarye") * (-4.2))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_52", function(payload)
    return math.max(((100 + (char_spell_count(payload.speaker, "ARVORE") * (-1.9))) + (char_skill(payload.speaker, "gramarye") * (-2.5))), 35)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_53", function(payload)
    return math.min((((2 + (char_spell_count(payload.speaker, "ARVORE") * 0.4)) + (char_skill(payload.speaker, "gramarye") * 0.65)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 40)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_54", function(payload)
    return math.min((((0 + (char_spell_count(payload.speaker, "ARVORE") * 0.08)) + (char_skill(payload.speaker, "gramarye") * 0.15)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 3)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_55", function(payload)
    return math.min(((0.15 + (char_spell_count(payload.speaker, "ARVORE") * 0.04)) + (char_skill(payload.speaker, "gramarye") * 0.08)), 3)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_56", function(payload)
    return (((150 + (char_spell_count(payload.speaker, "ARVORE") * 55)) + (char_skill(payload.speaker, "gramarye") * 112)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_57", function(payload)
    return (((680 + (char_spell_count(payload.speaker, "ARVORE") * 105)) + (char_skill(payload.speaker, "gramarye") * 252)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_58", function(payload)
    return math.max(((225 + (char_spell_count(payload.speaker, "ARVORE") * (-2.2))) + (char_skill(payload.speaker, "gramarye") * (-3.1))), 125)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_59", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "ARVORE") * (-2.2))) + (char_skill(payload.speaker, "gramarye") * (-3.1))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_60", function(payload)
    return math.min((((3 + (char_spell_count(payload.speaker, "ARVORE") * 0.45)) + (char_skill(payload.speaker, "gramarye") * 0.8)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception"))), 25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_61", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "ARVORE") * 0.18)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 6)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_62", function(payload)
    return (((482 + (char_spell_count(payload.speaker, "ARVORE") * 75)) + (char_skill(payload.speaker, "gramarye") * 258)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_63", function(payload)
    return (((2842 + (char_spell_count(payload.speaker, "ARVORE") * 210)) + (char_skill(payload.speaker, "gramarye") * 458)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_64", function(payload)
    return math.max(((1000 + (char_spell_count(payload.speaker, "ARVORE") * (-25.9))) + (char_skill(payload.speaker, "gramarye") * (-31.3))), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_65", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "ARVORE") * 2.1)) + (char_skill(payload.speaker, "gramarye") * (-4.5))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_66", function(payload)
    return (((25 + (get_actor_var_num(payload.speaker, "arvore_turn_into_tree_spell_count") * 2.6)) + (get_actor_var_num(payload.speaker, "arvore_turn_into_tree_gramarye_level") * 3.4)) * get_actor_var_num(payload.speaker, "arvore_turn_into_tree_intelligence"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_67", function(payload)
    return (((100 + (get_actor_var_num(payload.speaker, "arvore_turn_into_tree_spell_count") * 5.6)) + (get_actor_var_num(payload.speaker, "arvore_turn_into_tree_gramarye_level") * 7.1)) * get_actor_var_num(payload.speaker, "arvore_turn_into_tree_intelligence"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_68", function(payload)
    return ((6000 + (char_spell_level(payload.speaker, "homullus_sense_vampires_spell") * 3000)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_70", function(payload)
    return ((6000 + (char_spell_level(payload.speaker, "homullus_invisible_to_humans_spell") * 3000)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_71", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_restore_power_spell") * 350) + 400) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_72", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_restore_power_spell") * 850) + 1500) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_73", function(payload)
    return ((90000 + (char_spell_level(payload.speaker, "homullus_add_learning_focus_spell") * 12000)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_74", function(payload)
    return ((180000 + (char_spell_level(payload.speaker, "homullus_add_learning_focus_spell") * 25000)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_75", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_charm_feral_spell") * 5) + 20) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_76", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_charm_feral_spell") * 8) + 45) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_77", function(payload)
    return math.min((((char_spell_level(payload.speaker, "homullus_charm_feral_spell") * 1.2) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence"))), 70)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_78", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_charm_feral_spell") * 10) + 60) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_79", function(payload)
    return (((char_spell_level(payload.speaker, "homullus_charm_feral_spell") * 25) + 120) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_80", function(payload)
    return (char_stat(payload.speaker, "strength") * 2.5)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_81", function(payload)
    return (char_stat(payload.speaker, "strength") * 3.5)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_82", function(payload)
    return math.min((((char_spell_level(payload.speaker, "ierde_create_pits_spell") * 0.8) + 5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 40)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_83", function(payload)
    return math.min((((char_spell_level(payload.speaker, "ierde_create_pits_spell") * 0.4) + 0) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_85", function(payload)
    return math.min((((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 0.8) + 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_86", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 45) + 200) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_87", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 75) + 300) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_88", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_iron_armor_spell") * 36000) + 120000) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_89", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_iron_armor_spell") * 72000) + 360000) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_90", function(payload)
    return (4 + ((char_spell_level(payload.speaker, "ierde_knockback_punch_spell") * 1.5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_91", function(payload)
    return (15 + ((char_spell_level(payload.speaker, "ierde_knockback_punch_spell") * 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_92", function(payload)
    return (1 + ((char_spell_level(payload.speaker, "ierde_knockback_punch_spell") * 0.5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_93", function(payload)
    return (2 + ((char_spell_level(payload.speaker, "ierde_knockback_punch_spell") * 1) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_94", function(payload)
    return (1 + ((char_spell_level(payload.speaker, "ierde_reshape_the_earth_spell") * 0.5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_96", function(payload)
    return (1 + ((char_spell_level(payload.speaker, "ierde_reshape_the_earth_spell") * 0.25) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_97", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 1.5) + 20) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_98", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 5) + 50) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_99", function(payload)
    return math.min((((char_spell_level(payload.speaker, "ierde_stomp_ground_smash") * 0.7) + 5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_100", function(payload)
    return math.min((((char_spell_level(payload.speaker, "ierde_stomp_ground_smash_spell") * 0.7) + 5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_101", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_slow_enemies_spell") * 0.9) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_102", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_slow_enemies_spell") * 0.3) + 0) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_103", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_slow_enemies_spell") * 150) + 300) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_104", function(payload)
    return (((char_spell_level(payload.speaker, "ierde_slow_enemies_spell") * 350) + 1000) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)
