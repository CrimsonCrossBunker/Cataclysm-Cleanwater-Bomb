local ccb = require("ccb")
local services = ccb.services
local H = require("spell_math.helpers")
local char_stat = H.char_stat
local char_skill = H.char_skill
local char_spell_level = H.char_spell_level
local char_spell_count = H.char_spell_count
local get_actor_var_num = H.get_actor_var_num
local current_moon_phase_index = H.current_moon_phase_index
local weather_temp_kelvin = H.weather_temp_kelvin
local creature_is_outside = H.creature_is_outside
local char_has_item = H.char_has_item
local jmath_scaling_factor = H.jmath_scaling_factor
local jmath_int_to_level = H.jmath_int_to_level
local jmath_str_to_level = H.jmath_str_to_level
local jmath_per_to_level = H.jmath_per_to_level
local jmath_dex_to_level = H.jmath_dex_to_level

ccb.runtime.handler("wave14a_xedra_evolved_stat_69", function(payload)
    return jmath_int_to_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_84", function(payload)
    return jmath_str_to_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_95", function(payload)
    return jmath_per_to_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_105", function(payload)
    return (((char_spell_level(payload.speaker, "paraclesian_spell_dodge_bonus_sylph") * 1800) + 21000) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_106", function(payload)
    return (((char_spell_level(payload.speaker, "paraclesian_spell_dodge_bonus_sylph") * 4200) + 39000) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_107", function(payload)
    return char_spell_level(payload.speaker, "paraclesian_spell_make_gossamer")
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_1", function(payload)
    return ((not (not services.gameplay.environment.is_night())) and creature_is_outside(payload.speaker) and (current_moon_phase_index() ~= 0))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_108", function(payload)
    return (((75318 + (char_spell_count(payload.speaker, "SALAMANDER") * 19135)) + (char_skill(payload.speaker, "gramarye") * 28436)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_109", function(payload)
    return (((129425 + (char_spell_count(payload.speaker, "SALAMANDER") * 37512)) + (char_skill(payload.speaker, "gramarye") * 51835)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_110", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.08)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 5)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_111", function(payload)
    return math.max(((200 + (char_spell_count(payload.speaker, "SALAMANDER") * (-4.8))) + (char_skill(payload.speaker, "gramarye") * (-6.1))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_112", function(payload)
    return math.max(((125 + (char_spell_count(payload.speaker, "SALAMANDER") * (-2.6))) + (char_skill(payload.speaker, "gramarye") * (-3.2))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_113", function(payload)
    return (((6 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.9)) + (char_skill(payload.speaker, "gramarye") * 1.4)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_114", function(payload)
    return (((15 + (char_spell_count(payload.speaker, "SALAMANDER") * 2.1)) + (char_skill(payload.speaker, "gramarye") * 3.3)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_115", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "SALAMANDER") * (-3.5))) + (char_skill(payload.speaker, "gramarye") * (-4.9))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_116", function(payload)
    return math.max(((75 + (char_spell_count(payload.speaker, "SALAMANDER") * (-2.6))) + (char_skill(payload.speaker, "gramarye") * (-3.2))), 25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_117", function(payload)
    return (((23485 + (char_spell_count(payload.speaker, "SALAMANDER") * 9815)) + (char_skill(payload.speaker, "gramarye") * 18553)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_118", function(payload)
    return (((51398 + (char_spell_count(payload.speaker, "SALAMANDER") * 24851)) + (char_skill(payload.speaker, "gramarye") * 39915)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_119", function(payload)
    return math.max(((250 + (char_spell_count(payload.speaker, "SALAMANDER") * (-5.9))) + (char_skill(payload.speaker, "gramarye") * (-8.2))), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_120", function(payload)
    return math.max(((1000 + (char_spell_count(payload.speaker, "SALAMANDER") * (-8.2))) + (char_skill(payload.speaker, "gramarye") * (-12.6))), 750)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_121", function(payload)
    return math.max(((250 + (char_spell_count(payload.speaker, "SALAMANDER") * (-4.3))) + (char_skill(payload.speaker, "gramarye") * (-6))), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_122", function(payload)
    return math.max(((800 + (char_spell_count(payload.speaker, "SALAMANDER") * (-10.9))) + (char_skill(payload.speaker, "gramarye") * (-13.1))), 550)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_123", function(payload)
    return (((23318 + (char_spell_count(payload.speaker, "SALAMANDER") * 6135)) + (char_skill(payload.speaker, "gramarye") * 11436)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_124", function(payload)
    return (((79425 + (char_spell_count(payload.speaker, "SALAMANDER") * 15512)) + (char_skill(payload.speaker, "gramarye") * 23835)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_125", function(payload)
    return math.max(((150 + (char_spell_count(payload.speaker, "SALAMANDER") * (-3.9))) + (char_skill(payload.speaker, "gramarye") * (-4.7))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_126", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.6)) + (char_skill(payload.speaker, "gramarye") * 1)), 25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_127", function(payload)
    return (((1259 + (char_spell_count(payload.speaker, "SALAMANDER") * 26)) + (char_skill(payload.speaker, "gramarye") * 112)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_128", function(payload)
    return (((3482 + (char_spell_count(payload.speaker, "SALAMANDER") * 85)) + (char_skill(payload.speaker, "gramarye") * 295)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_129", function(payload)
    return math.max(((250 + (char_spell_count(payload.speaker, "SALAMANDER") * (-6.9))) + (char_skill(payload.speaker, "gramarye") * (-8.6))), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_130", function(payload)
    return (((8952 + (char_spell_count(payload.speaker, "SALAMANDER") * 4284)) + (char_skill(payload.speaker, "gramarye") * 9815)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_131", function(payload)
    return (((32485 + (char_spell_count(payload.speaker, "SALAMANDER") * 9985)) + (char_skill(payload.speaker, "gramarye") * 22815)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_132", function(payload)
    return math.max(((550 + (char_spell_count(payload.speaker, "SALAMANDER") * (-8.4))) + (char_skill(payload.speaker, "gramarye") * (-11.9))), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_133", function(payload)
    return math.max(((250 + (char_spell_count(payload.speaker, "SALAMANDER") * (-5.9))) + (char_skill(payload.speaker, "gramarye") * (-7.9))), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_134", function(payload)
    return (((11385 + (char_spell_count(payload.speaker, "SALAMANDER") * 1823)) + (char_skill(payload.speaker, "gramarye") * 4552)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_135", function(payload)
    return (((48135 + (char_spell_count(payload.speaker, "SALAMANDER") * 5842)) + (char_skill(payload.speaker, "gramarye") * 11253)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_136", function(payload)
    return math.max(((700 + (char_spell_count(payload.speaker, "SALAMANDER") * (-14.4))) + (char_skill(payload.speaker, "gramarye") * (-16.5))), 450)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_137", function(payload)
    return math.max(((500 + (char_spell_count(payload.speaker, "SALAMANDER") * (-14.2))) + (char_skill(payload.speaker, "gramarye") * (-16.9))), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_138", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.16)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 8)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_139", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.22)) + (char_skill(payload.speaker, "gramarye") * 0.4)), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_140", function(payload)
    return (((22845 + (char_spell_count(payload.speaker, "SALAMANDER") * 2548)) + (char_skill(payload.speaker, "gramarye") * 8165)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_141", function(payload)
    return (((49285 + (char_spell_count(payload.speaker, "SALAMANDER") * 5942)) + (char_skill(payload.speaker, "gramarye") * 14953)) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_142", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.42)) + (char_skill(payload.speaker, "gramarye") * 0.65)), 18)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_143", function(payload)
    return math.max(((400 + (char_spell_count(payload.speaker, "SALAMANDER") * (-14.4))) + (char_skill(payload.speaker, "gramarye") * (-16.5))), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_144", function(payload)
    return math.max(((300 + (char_spell_count(payload.speaker, "SALAMANDER") * (-14.2))) + (char_skill(payload.speaker, "gramarye") * (-16.9))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_145", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.75)) + (char_skill(payload.speaker, "gramarye") * 1.25)), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_146", function(payload)
    return math.max(((100 + (char_spell_count(payload.speaker, "SALAMANDER") * (-6.9))) + (char_skill(payload.speaker, "gramarye") * (-8.5))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_147", function(payload)
    return ((14 + (char_spell_count(payload.speaker, "SALAMANDER") * 1.5)) + (char_skill(payload.speaker, "gramarye") * 5.6))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_148", function(payload)
    return ((27 + (char_spell_count(payload.speaker, "SALAMANDER") * 2.6)) + (char_skill(payload.speaker, "gramarye") * 8.9))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_149", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.15)) + (char_skill(payload.speaker, "gramarye") * 0.4)), 8)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_150", function(payload)
    return math.min(((30 + (char_spell_count(payload.speaker, "SALAMANDER") * 3.6)) + (char_skill(payload.speaker, "gramarye") * 5.5)), 120)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_151", function(payload)
    return math.max(((350 + (char_spell_count(payload.speaker, "SALAMANDER") * (-3.5))) + (char_skill(payload.speaker, "gramarye") * (-4.9))), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_152", function(payload)
    return math.max(((100 + (char_spell_count(payload.speaker, "SALAMANDER") * (-6.9))) + (char_skill(payload.speaker, "gramarye") * (-8.5))), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_153", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.29)) + (char_skill(payload.speaker, "gramarye") * 0.46)), 12)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_154", function(payload)
    return math.max(((350 + (char_spell_count(payload.speaker, "SALAMANDER") * (-4.2))) + (char_skill(payload.speaker, "gramarye") * (-6.4))), 200)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_155", function(payload)
    return math.max(((200 + (char_spell_count(payload.speaker, "SALAMANDER") * (-5.8))) + (char_skill(payload.speaker, "gramarye") * (-7.2))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_156", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.52)) + (char_skill(payload.speaker, "gramarye") * 0.85)), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_157", function(payload)
    return math.max(((450 + (char_spell_count(payload.speaker, "SALAMANDER") * (-4.2))) + (char_skill(payload.speaker, "gramarye") * (-6))), 350)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_158", function(payload)
    return math.max(((180000 + (char_spell_count(payload.speaker, "SALAMANDER") * (-986))) + (char_skill(payload.speaker, "gramarye") * (-3185))), 6000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_2", function(payload)
    return (char_has_item(payload.speaker, "torch_lit") or char_has_item(payload.speaker, "candle_lit") or char_has_item(payload.speaker, "oil_lamp_on") or char_has_item(payload.speaker, "oil_lamp_clay_on") or char_has_item(payload.speaker, "cigar_lit") or char_has_item(payload.speaker, "cig_lit") or (get_actor_var_num(payload.speaker, "salamander_near_fire") == 1) or (weather_temp_kelvin() >= ((((80) - 32) * 5 / 9) + 273.15)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_159", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.15)) + (char_skill(payload.speaker, "gramarye") * 0.37)), 9)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_160", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.15)) + (char_skill(payload.speaker, "gramarye") * 0.37)), 5)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_161", function(payload)
    return math.max(((750 + (char_spell_count(payload.speaker, "SALAMANDER") * (-8.5))) + (char_skill(payload.speaker, "gramarye") * (-11.9))), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_162", function(payload)
    return ((65 + (char_spell_count(payload.speaker, "SALAMANDER") * 8.5)) + (char_skill(payload.speaker, "gramarye") * 12.9))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_163", function(payload)
    return ((169 + (char_spell_count(payload.speaker, "SALAMANDER") * 15.9)) + (char_skill(payload.speaker, "gramarye") * 23.1))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_164", function(payload)
    return math.min(((4 + (char_spell_count(payload.speaker, "SALAMANDER") * 0.6)) + (char_skill(payload.speaker, "gramarye") * 1.5)), 35)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_165", function(payload)
    return math.max(((175 + (char_spell_count(payload.speaker, "SALAMANDER") * (-6.9))) + (char_skill(payload.speaker, "gramarye") * (-8.1))), 55)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_166", function(payload)
    return math.max(((2250 + (char_spell_count(payload.speaker, "SALAMANDER") * (-23.5))) + (char_skill(payload.speaker, "gramarye") * (-37.6))), 1750)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_167", function(payload)
    return (4 + ((char_spell_level(payload.speaker, "sylph_charge_dash_spell") * 1) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity"))))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_168", function(payload)
    return jmath_dex_to_level(payload, 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_169", function(payload)
    return (((char_spell_level(payload.speaker, "pushing_wind") * 0.25) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_170", function(payload)
    return (((char_spell_level(payload.speaker, "pushing_wind") * 0.25) + 6) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_171", function(payload)
    return (((char_spell_level(payload.speaker, "pushing_wind") * 1.2) + 1) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_172", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_clear_the_air") * 0.9) + 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "perception")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_173", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_hindering_wind_spell") * 1.2) + 1) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_174", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_massive_lightning_bolt_spell") * 3) + 25) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_175", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_massive_lightning_bolt_spell") * 7.5) + 110) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_176", function(payload)
    return math.min((((char_spell_level(payload.speaker, "sylph_massive_lightning_bolt_spell") * 0.9) + 4) * jmath_scaling_factor(payload, char_stat(payload.speaker, "intelligence"))), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_177", function(payload)
    return (((char_spell_level(payload.speaker, "zap_electrical_emission") * 1) + 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_178", function(payload)
    return (((char_spell_level(payload.speaker, "zap_electrical_emission") * 4) + 7) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_179", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_call_lightning") * 3) + 6) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_180", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_call_lightning") * 4) + 26) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_181", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_call_lightning") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_182", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_crash_of_lightning") * 3) + 6) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_183", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_crash_of_lightning") * 4) + 26) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_184", function(payload)
    return (((char_spell_level(payload.speaker, "sylph_crash_of_lightning") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_185", function(payload)
    return (((char_spell_level(payload.speaker, "electrical_field") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_186", function(payload)
    return (((char_spell_level(payload.speaker, "lightning_field") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_187", function(payload)
    return (((char_spell_level(payload.speaker, "acidic_mist") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_188", function(payload)
    return (((char_spell_level(payload.speaker, "deadly_mist") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_189", function(payload)
    return (((char_spell_level(payload.speaker, "undine_bash_and_slow_spell") * 2) + 15) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_190", function(payload)
    return (((char_spell_level(payload.speaker, "undine_bash_and_slow_spell") * 5) + 55) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_191", function(payload)
    return (((char_spell_level(payload.speaker, "undine_bash_and_slow_spell") * 1.1) + 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_192", function(payload)
    return (((char_spell_level(payload.speaker, "undine_bash_and_slow_spell") * 75) + 200) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_193", function(payload)
    return (((char_spell_level(payload.speaker, "undine_bash_and_slow_spell") * 150) + 800) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_194", function(payload)
    return math.min((((char_spell_level(payload.speaker, "undine_drag_inward_spell") * 0.8) + 5) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 40)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_195", function(payload)
    return math.min((((char_spell_level(payload.speaker, "undine_drag_inward_spell") * 0.25) + 3) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_196", function(payload)
    return (((char_spell_level(payload.speaker, "undine_drag_inward_spell") * 100) + 200) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_197", function(payload)
    return (((char_spell_level(payload.speaker, "undine_drag_inward_spell") * 200) + 800) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_198", function(payload)
    return (((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 3) + 40) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_199", function(payload)
    return (((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 9) + 100) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_200", function(payload)
    return math.min((((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 0.75) + 4) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_201", function(payload)
    return math.min((((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 0.3) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength"))), 6)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_202", function(payload)
    return (((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 0.25) + 1) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_203", function(payload)
    return (((char_spell_level(payload.speaker, "undine_tidal_wave_spell") * 0.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "strength")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_204", function(payload)
    return (((char_spell_level(payload.speaker, "create_fog") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_205", function(payload)
    return (((char_spell_level(payload.speaker, "fog_bank") * 1.5) + 2) * jmath_scaling_factor(payload, char_stat(payload.speaker, "dexterity")))
end)
