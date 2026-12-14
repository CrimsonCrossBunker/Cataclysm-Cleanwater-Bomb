local ccb = require("ccb")
local services = ccb.services
local H = require("spell_math.helpers")
local char_skill = H.char_skill
local char_spell_count = H.char_spell_count
local char_sum_traits_cat = H.char_sum_traits_cat
local creature_effect_intensity = H.creature_effect_intensity
local get_global_var_num = H.get_global_var_num
local creature_is_outside = H.creature_is_outside
local creature_on_terrain_flag = H.creature_on_terrain_flag

ccb.runtime.handler("wave14a_xedra_evolved_stat_263", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.8)) + char_skill(payload.speaker, "gramarye")), 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_264", function(payload)
    return (math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.25)) + (char_skill(payload.speaker, "gramarye") * 0.5)), 15) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.5) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_265", function(payload)
    return (math.max(((150 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 3)) - (char_skill(payload.speaker, "gramarye") * 4)), 50) * ((get_global_var_num("global_what_is_the_season") == 3) and (4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_266", function(payload)
    return ((27095 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 4521)) + (char_skill(payload.speaker, "gramarye") * 6241))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_267", function(payload)
    return ((70912 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 8491)) + (char_skill(payload.speaker, "gramarye") * 18405))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_268", function(payload)
    return math.max(((200 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 2)) - (char_skill(payload.speaker, "gramarye") * 6)), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_269", function(payload)
    return (math.max(((1000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 8)) - (char_skill(payload.speaker, "gramarye") * 10)), 500) * ((get_global_var_num("global_what_is_the_season") == 4) and (10000) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_270", function(payload)
    return math.max(((6000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 150)) - (char_skill(payload.speaker, "gramarye") * 75)), 1500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_271", function(payload)
    return (((90854 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 18625)) + (char_skill(payload.speaker, "gramarye") * 38543)) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.3) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_272", function(payload)
    return (((244800 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 41835)) + (char_skill(payload.speaker, "gramarye") * 98515)) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.2) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_273", function(payload)
    return math.max(((500 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 4)) - (char_skill(payload.speaker, "gramarye") * 8)), 350)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_274", function(payload)
    return math.max(((6000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 50)) - (char_skill(payload.speaker, "gramarye") * 120)), 2000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_275", function(payload)
    return ((20864 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 7534)) + (char_skill(payload.speaker, "gramarye") * 9852))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_276", function(payload)
    return ((85346 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 17854)) + (char_skill(payload.speaker, "gramarye") * 21852))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_277", function(payload)
    return math.max(((500 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 6)) - (char_skill(payload.speaker, "gramarye") * 10)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_278", function(payload)
    return math.max(((3000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 75)) - (char_skill(payload.speaker, "gramarye") * 100)), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_279", function(payload)
    return ((44522 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 11741)) + (char_skill(payload.speaker, "gramarye") * 21399))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_280", function(payload)
    return ((100520 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 16438)) + (char_skill(payload.speaker, "gramarye") * 54992))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_281", function(payload)
    return ((creature_effect_intensity(payload.speaker, "effect_changeling_spring_enchanted_butterfly_wings") > (-1)) and (0) or (math.max(((350 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 3)) - (char_skill(payload.speaker, "gramarye") * 6)), 200)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_282", function(payload)
    return ((creature_effect_intensity(payload.speaker, "effect_changeling_spring_enchanted_butterfly_wings") > (-1)) and (0) or (math.max(((350 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 4)) - (char_skill(payload.speaker, "gramarye") * 10)), 150)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_283", function(payload)
    return ((1 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.05)) + (char_skill(payload.speaker, "gramarye") * 0.25))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_284", function(payload)
    return ((1 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.12)) + (char_skill(payload.speaker, "gramarye") * 0.5))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_285", function(payload)
    return math.max(((750 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 6)) - (char_skill(payload.speaker, "gramarye") * 12)), 450)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_6", function(payload)
    return (creature_is_outside(payload.interlocutor) and creature_on_terrain_flag(payload.interlocutor, "DIGGABLE"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_7", function(payload)
    return (0 == 0)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_286", function(payload)
    return math.min(((20 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.5)) + (char_skill(payload.speaker, "gramarye") * 1.25)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_287", function(payload)
    return (math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.2)) + (char_skill(payload.speaker, "gramarye") * 0.5)), 16) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_288", function(payload)
    return math.max(((850 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 7)) - (char_skill(payload.speaker, "gramarye") * 13)), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_289", function(payload)
    return math.max(((6000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 75)) - (char_skill(payload.speaker, "gramarye") * 120)), 1500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_290", function(payload)
    return (((42 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 1)) + (char_skill(payload.speaker, "gramarye") * 4)) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_291", function(payload)
    return (((78 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 2.5)) + (char_skill(payload.speaker, "gramarye") * 12)) * ((get_global_var_num("global_what_is_the_season") == 3) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_292", function(payload)
    return math.min(((0 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.1)) + (char_skill(payload.speaker, "gramarye") * 0.25)), 4)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_293", function(payload)
    return ((1385 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 254)) + (char_skill(payload.speaker, "gramarye") * 544))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_294", function(payload)
    return ((3482 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 518)) + (char_skill(payload.speaker, "gramarye") * 815))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_295", function(payload)
    return math.max(((1100 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SPRING") * 12)) - (char_skill(payload.speaker, "gramarye") * 25)), 650)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_296", function(payload)
    return ((76628 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 14496)) + (char_skill(payload.speaker, "gramarye") * 29521))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_297", function(payload)
    return ((169485 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 45508)) + (char_skill(payload.speaker, "gramarye") * 116805))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_298", function(payload)
    return math.max(((250 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (char_skill(payload.speaker, "gramarye") * 4.5)), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_299", function(payload)
    return (math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 0.25)) + (char_skill(payload.speaker, "gramarye") * 0.5)), 12) * ((get_global_var_num("global_what_is_the_season") == 2) and (1.35) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_300", function(payload)
    return math.max(((150 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (char_skill(payload.speaker, "gramarye") * 4)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_301", function(payload)
    return (((2285 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 915)) + (char_skill(payload.speaker, "gramarye") * 3045)) * ((get_global_var_num("global_what_is_the_season") == 4) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_302", function(payload)
    return (((6185 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2025)) + (char_skill(payload.speaker, "gramarye") * 7185)) * ((get_global_var_num("global_what_is_the_season") == 4) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_303", function(payload)
    return math.max(((300 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5)) - (char_skill(payload.speaker, "gramarye") * 4)), 120)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_304", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 0.5)) + (char_skill(payload.speaker, "gramarye") * 1)), 25)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_305", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 0.2)) + (char_skill(payload.speaker, "gramarye") * 0.5)), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_306", function(payload)
    return ((5438 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2381)) + (char_skill(payload.speaker, "gramarye") * 3815))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_307", function(payload)
    return ((18513 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5731)) + (char_skill(payload.speaker, "gramarye") * 9885))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_308", function(payload)
    return math.max(((400 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5)) - (char_skill(payload.speaker, "gramarye") * 11)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_309", function(payload)
    return ((40 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) + (char_skill(payload.speaker, "gramarye") * 4.5))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_310", function(payload)
    return ((85 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 4.5)) + (char_skill(payload.speaker, "gramarye") * 8))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_311", function(payload)
    return math.max(((800 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 8)) - (char_skill(payload.speaker, "gramarye") * 15)), 400)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_8", function(payload)
    return (creature_is_outside(payload.speaker) and ((services.weather_snapshot().id == "lightning") or (services.weather_snapshot().id == "thunder") or (services.weather_snapshot().id == "rainstorm") or (services.weather_snapshot().id == "magic_weather_lightning") or (services.weather_snapshot().id == "magic_weather_thunder") or (services.weather_snapshot().id == "magic_weather_rainstorm")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_312", function(payload)
    return ((3825 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 1152)) + (char_skill(payload.speaker, "gramarye") * 4852))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_313", function(payload)
    return ((8642 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2852)) + (char_skill(payload.speaker, "gramarye") * 9852))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_314", function(payload)
    return math.max(((550 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5)) - (char_skill(payload.speaker, "gramarye") * 10)), 200)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_315", function(payload)
    return ((80925 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 45932)) + (char_skill(payload.speaker, "gramarye") * 70478))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_316", function(payload)
    return ((199862 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 76236)) + (char_skill(payload.speaker, "gramarye") * 136945))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_317", function(payload)
    return math.max(((750 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 3)) - (char_skill(payload.speaker, "gramarye") * 7)), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_9", function(payload)
    return (creature_is_outside(payload.speaker) and (not (services.time_snapshot().season_id == "winter")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_359", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 0.04) + (char_skill(payload.speaker, "gramarye") * 0.1)) + 1)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_360", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 0.12) + (char_skill(payload.speaker, "gramarye") * 0.25)) + 2)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_361", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 340) + (char_skill(payload.speaker, "gramarye") * 2700)) + 14200)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_362", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 620) + (char_skill(payload.speaker, "gramarye") * 11300)) + 52300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_363", function(payload)
    return math.max(((1200 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 15)) - (char_skill(payload.speaker, "gramarye") * 40)), 550)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_364", function(payload)
    return math.max(((400 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 8)) - (char_skill(payload.speaker, "gramarye") * 15)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_365", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 4.5) + (char_skill(payload.speaker, "gramarye") * 20)) + 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_366", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 9) + (char_skill(payload.speaker, "gramarye") * 30)) + 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_367", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 691) + (char_skill(payload.speaker, "gramarye") * 3246)) + 8259)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_368", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 1685) + (char_skill(payload.speaker, "gramarye") * 8388)) + 26221)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_369", function(payload)
    return math.max(((450 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 5)) - (char_skill(payload.speaker, "gramarye") * 15)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_370", function(payload)
    return math.max(((150 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 3)) - (char_skill(payload.speaker, "gramarye") * 8)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_371", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 3) + (char_skill(payload.speaker, "gramarye") * 20)) + 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_372", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 7) + (char_skill(payload.speaker, "gramarye") * 30)) + 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_373", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 286) + (char_skill(payload.speaker, "gramarye") * 2455)) + 5824)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_374", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 773) + (char_skill(payload.speaker, "gramarye") * 6250)) + 19375)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_375", function(payload)
    return math.max(((700 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_NOBLE", "ALL") * 9)) - (char_skill(payload.speaker, "gramarye") * 25)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_376", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 3) + (char_skill(payload.speaker, "gramarye") * 10)) + 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_377", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 7) + (char_skill(payload.speaker, "gramarye") * 25)) + 60)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_378", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 286) + (char_skill(payload.speaker, "gramarye") * 3455)) + 9450)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_379", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 850) + (char_skill(payload.speaker, "gramarye") * 8641)) + 33145)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_380", function(payload)
    return math.max(((600 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 8)) - (char_skill(payload.speaker, "gramarye") * 25)), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_381", function(payload)
    return math.max(((200 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 4)) - (char_skill(payload.speaker, "gramarye") * 8)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_382", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 3) + (char_skill(payload.speaker, "gramarye") * 10)) + 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_383", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 7) + (char_skill(payload.speaker, "gramarye") * 20)) + 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_384", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 286) + (char_skill(payload.speaker, "gramarye") * 2455)) + 5824)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_385", function(payload)
    return (((char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 773) + (char_skill(payload.speaker, "gramarye") * 6250)) + 19375)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_386", function(payload)
    return math.max(((750 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 9)) - (char_skill(payload.speaker, "gramarye") * 25)), 350)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_387", function(payload)
    return math.max(((200 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 4)) - (char_skill(payload.speaker, "gramarye") * 8)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_388", function(payload)
    return math.max(((200 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_TROW", "ALL") * 2)) - (char_skill(payload.speaker, "gramarye") * 5)), 35)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_389", function(payload)
    return math.max(((150 - (char_sum_traits_cat(payload.speaker, "FAIR_FOLK_COMMONER_TROW", "ALL") * 3)) - (char_skill(payload.speaker, "gramarye") * 6)), 50)
end)
