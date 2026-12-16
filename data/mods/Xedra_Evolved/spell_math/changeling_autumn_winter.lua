local ccb = require("ccb")
local services = ccb.services
local H = require("spell_math.helpers")
local char_skill = H.char_skill
local char_spell_count = H.char_spell_count
local get_global_var_num = H.get_global_var_num
local creature_is_outside = H.creature_is_outside
local creature_has_species = H.creature_has_species

ccb.runtime.handler("wave14a_xedra_evolved_stat_226", function(payload)
    return (math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.4)) + (char_skill(payload.speaker, "gramarye") * 0.7)), 13) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.5) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_227", function(payload)
    return math.max(((100 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3)) - (char_skill(payload.speaker, "gramarye") * 5)), 40)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_228", function(payload)
    return ((19085 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 9185)) + (char_skill(payload.speaker, "gramarye") * 19485))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_229", function(payload)
    return ((51385 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 16712)) + (char_skill(payload.speaker, "gramarye") * 31085))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_230", function(payload)
    return math.max(((250 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3)) - (char_skill(payload.speaker, "gramarye") * 8)), 125)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_231", function(payload)
    return math.max(((200 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3)) - (char_skill(payload.speaker, "gramarye") * 7)), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_232", function(payload)
    return (((15 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 1.6)) + (char_skill(payload.speaker, "gramarye") * 3)) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_233", function(payload)
    return (((40 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3.2)) + (char_skill(payload.speaker, "gramarye") * 7.5)) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_234", function(payload)
    return (math.min(((4 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.21)) + (char_skill(payload.speaker, "gramarye") * 0.65)), 15) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_235", function(payload)
    return (math.min(((7 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.45)) + (char_skill(payload.speaker, "gramarye") * 0.96)), 30) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_236", function(payload)
    return ((320 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 80)) + (char_skill(payload.speaker, "gramarye") * 125))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_237", function(payload)
    return ((681 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 154)) + (char_skill(payload.speaker, "gramarye") * 271))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_238", function(payload)
    return math.max(((300 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3)) - (char_skill(payload.speaker, "gramarye") * 8)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_5", function(payload)
    return (creature_has_species(payload.interlocutor, "CYBORG") or (creature_has_species(payload.interlocutor, "ROBOT") and (not creature_has_species(payload.interlocutor, "YRAX"))) or creature_has_species(payload.interlocutor, "ROBOT_FLYING") or ((char_skill(payload.speaker, "gramarye") >= 9) and creature_has_species(payload.interlocutor, "YRAX")))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_239", function(payload)
    return ((235 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 52)) + (char_skill(payload.speaker, "gramarye") * 185))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_240", function(payload)
    return ((812 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 125)) + (char_skill(payload.speaker, "gramarye") * 322))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_241", function(payload)
    return math.max(((300 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (char_skill(payload.speaker, "gramarye") * 7)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_242", function(payload)
    return (((1905 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 209)) + (char_skill(payload.speaker, "gramarye") * 684)) * ((get_global_var_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_243", function(payload)
    return (((5690 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 581)) + (char_skill(payload.speaker, "gramarye") * 1185)) * ((get_global_var_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_244", function(payload)
    return math.max(((500 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 7)) - (char_skill(payload.speaker, "gramarye") * 11)), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_245", function(payload)
    return ((19852 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 5852)) + (char_skill(payload.speaker, "gramarye") * 11512))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_246", function(payload)
    return ((40851 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 16815)) + (char_skill(payload.speaker, "gramarye") * 32945))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_247", function(payload)
    return math.max(((450 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 5)) - (char_skill(payload.speaker, "gramarye") * 8)), 250)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_248", function(payload)
    return math.max(((500 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 8)) - (char_skill(payload.speaker, "gramarye") * 15)), 150)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_249", function(payload)
    return math.min(((0 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.05)) - (char_skill(payload.speaker, "gramarye") * 0.1)), 3)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_250", function(payload)
    return math.max(((800 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 8)) - (char_skill(payload.speaker, "gramarye") * 15)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_251", function(payload)
    return math.max(((30000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 250)) - (char_skill(payload.speaker, "gramarye") * 500)), 6000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_252", function(payload)
    return (math.min(((4 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.4)) + (char_skill(payload.speaker, "gramarye") * 1)), 25) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.5) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_253", function(payload)
    return (math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.4)) + (char_skill(payload.speaker, "gramarye") * 1)), 20) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.5) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_254", function(payload)
    return math.max(((750 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (char_skill(payload.speaker, "gramarye") * 8)), 500)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_255", function(payload)
    return math.max(((250 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 5)) - (char_skill(payload.speaker, "gramarye") * 10)), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_256", function(payload)
    return (((13 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 1)) + (char_skill(payload.speaker, "gramarye") * 2)) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_257", function(payload)
    return (((24 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 1.8)) + (char_skill(payload.speaker, "gramarye") * 3)) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_258", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.5)) + (char_skill(payload.speaker, "gramarye") * 1)), 20)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_259", function(payload)
    return (((1 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.1)) + (char_skill(payload.speaker, "gramarye") * 0.3333)) * ((get_global_var_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_260", function(payload)
    return ((805 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 75)) + (char_skill(payload.speaker, "gramarye") * 165))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_261", function(payload)
    return ((2105 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 195)) + (char_skill(payload.speaker, "gramarye") * 328))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_262", function(payload)
    return math.max(((2000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 19)) - (char_skill(payload.speaker, "gramarye") * 28)), 1000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_318", function(payload)
    return math.min(((1 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.1)) + (char_skill(payload.speaker, "gramarye") * 0.2)), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_319", function(payload)
    return (((5831 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 2882)) + (char_skill(payload.speaker, "gramarye") * 15385)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_320", function(payload)
    return (((19850 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 9850)) + (char_skill(payload.speaker, "gramarye") * 35482)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_321", function(payload)
    return math.max(((150 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 4)) - (char_skill(payload.speaker, "gramarye") * 6)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_322", function(payload)
    return ((6481 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3192)) + (char_skill(payload.speaker, "gramarye") * 16972))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_323", function(payload)
    return ((20915 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 10921)) + (char_skill(payload.speaker, "gramarye") * 42392))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_324", function(payload)
    return math.max(((125 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3.5)) - (char_skill(payload.speaker, "gramarye") * 6)), 50)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_325", function(payload)
    return (((2413 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 912)) + (char_skill(payload.speaker, "gramarye") * 3758)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_326", function(payload)
    return (((5682 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 2782)) + (char_skill(payload.speaker, "gramarye") * 8372)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_327", function(payload)
    return math.max(((200 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 4)) - (char_skill(payload.speaker, "gramarye") * 6)), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_328", function(payload)
    return math.min(((3 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.45)) + (char_skill(payload.speaker, "gramarye") * 0.85)), 30)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_329", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.25)) + (char_skill(payload.speaker, "gramarye") * 0.5)), 13)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_330", function(payload)
    return math.max(((150 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3)) - (char_skill(payload.speaker, "gramarye") * 5)), 65)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_10", function(payload)
    return (not (services.time_snapshot().season_id == "summer"))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_331", function(payload)
    return (((788 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 253)) + (char_skill(payload.speaker, "gramarye") * 672)) * ((get_global_var_num("global_what_is_the_season") == 4) and (2.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_332", function(payload)
    return (((1531 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 585)) + (char_skill(payload.speaker, "gramarye") * 1585)) * ((get_global_var_num("global_what_is_the_season") == 4) and (5.9) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_333", function(payload)
    return math.max(((150 - char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER")) - (char_skill(payload.speaker, "gramarye") * 2)), 75)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_334", function(payload)
    return (((1733 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 557)) + (char_skill(payload.speaker, "gramarye") * 1680)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_335", function(payload)
    return (((3368 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1345)) + (char_skill(payload.speaker, "gramarye") * 3963)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_336", function(payload)
    return math.max(((250 - char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER")) - (char_skill(payload.speaker, "gramarye") * 2)), 120)
end)

ccb.runtime.handler("wave14a_xedra_evolved_cond_11", function(payload)
    return (creature_is_outside(payload.interlocutor) and (not services.gameplay.environment.is_night()))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_337", function(payload)
    return ((4 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.25)) + (char_skill(payload.speaker, "gramarye") * 1.25))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_338", function(payload)
    return ((10 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.8)) + (char_skill(payload.speaker, "gramarye") * 3))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_339", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.1)) + (char_skill(payload.speaker, "gramarye") * 0.2)), 7)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_340", function(payload)
    return math.min(((30 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1)) + (char_skill(payload.speaker, "gramarye") * 2)), 80)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_341", function(payload)
    return (((282 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 34)) + (char_skill(payload.speaker, "gramarye") * 56)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.6) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_342", function(payload)
    return (((642 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 82)) + (char_skill(payload.speaker, "gramarye") * 132)) * ((get_global_var_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_343", function(payload)
    return math.max(((200 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3)) - (char_skill(payload.speaker, "gramarye") * 5)), 100)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_344", function(payload)
    return ((48462 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 6451)) + (char_skill(payload.speaker, "gramarye") * 11715))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_345", function(payload)
    return ((108164 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 15985)) + (char_skill(payload.speaker, "gramarye") * 27054))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_346", function(payload)
    return math.max(((450 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 2)) - (char_skill(payload.speaker, "gramarye") * 4)), 300)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_347", function(payload)
    return ((10 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1.5)) + (char_skill(payload.speaker, "gramarye") * 2))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_348", function(payload)
    return ((25 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 4)) + (char_skill(payload.speaker, "gramarye") * 6))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_349", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.35)) + (char_skill(payload.speaker, "gramarye") * 0.65)), 15)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_350", function(payload)
    return math.min(((2 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.2)) + (char_skill(payload.speaker, "gramarye") * 0.4)), 10)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_351", function(payload)
    return ((8 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1)) + (char_skill(payload.speaker, "gramarye") * 1.8))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_352", function(payload)
    return ((20 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3)) + (char_skill(payload.speaker, "gramarye") * 4))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_353", function(payload)
    return math.max(((1500 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 10)) - (char_skill(payload.speaker, "gramarye") * 25)), 800)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_354", function(payload)
    return math.max(((3000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 50)) - (char_skill(payload.speaker, "gramarye") * 150)), 1000)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_355", function(payload)
    return (((5978 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 2684)) + (char_skill(payload.speaker, "gramarye") * 8225)) * ((get_global_var_num("global_what_is_the_season") == 4) and (1.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_356", function(payload)
    return (((28028 + (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 13630)) + (char_skill(payload.speaker, "gramarye") * 30212)) * ((get_global_var_num("global_what_is_the_season") == 4) and (1.4) or (1)))
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_357", function(payload)
    return math.max(((600 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 5)) - (char_skill(payload.speaker, "gramarye") * 10)), 400)
end)

ccb.runtime.handler("wave14a_xedra_evolved_stat_358", function(payload)
    return math.max(((2000 - (char_spell_count(payload.speaker, "CHANGELING_SEASONAL_MAGIC_WINTER") * 10)) - (char_skill(payload.speaker, "gramarye") * 50)), 500)
end)
