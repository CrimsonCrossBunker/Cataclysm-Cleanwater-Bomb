local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local weather_glamour = require("logic.shared.weather_glamour")
local services = ccb.services

local FAIR_FOLK_TRAITS = {
    "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE", "CHANGELING_MAGIC",
}

local RIGHT_OF_PASSAGE_SPECIES = {
    "PLANT", "MIGO", "CHANGELING", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE",
}

local FLOWER_WARRIOR_TER_FLAGS = { "PLOWABLE", "TREE", "SHRUB", "YOUNG" }

local SEASON_CODES = {
    spring = 1,
    summer = 2,
    autumn = 3,
    winter = 4,
}

local FREEZING_KELVIN = ((31 - 32) * 5 / 9) + 273.15

local function current_season_id()
    local snap = services.time_snapshot()
    return snap and snap.season_id or nil
end

local function global_season_num()
    return core.global_num("global_what_is_the_season")
end

local function creature_outside(creature)
    local snap = core.creature_snap(creature)
    return snap ~= nil and snap.outside == true
end

local function creature_has_any_species(creature, species_list)
    if not creature then
        return false
    end
    for _, sp in ipairs(species_list) do
        if core.has_species(creature, sp) then
            return true
        end
    end
    return false
end

local function pos_has_any_terrain_flag(pos, flags)
    if not pos then
        return false
    end
    for _, fl in ipairs(flags) do
        if core.pos_terrain_has_flag(pos, fl) then
            return true
        end
    end
    return false
end

local function compute_glamour_bounds(caster, school, lo_base, lo_spell, lo_skill, hi_base, hi_spell, hi_skill)
    local cnt = core.spell_count(caster, school)
    local sk = core.skill(caster, "gramarye")
    return lo_base + (cnt * lo_spell) + (sk * lo_skill), hi_base + (cnt * hi_spell) + (sk * hi_skill)
end

local function choose_square(actor, prompt_text, range)
    if not core.is_avatar(actor) then
        return nil
    end
    local ok, pos = pcall(services.targeting.choose_visible_map_square, services.translate(prompt_text), range)
    if ok then
        return pos
    end
    return nil
end

local function apply_spring_outside_healing(actor)
    local dur = services.random.native_float(core.var_num(actor, "spell_low_duration"), core.var_num(actor, "spell_high_duration"))
    core.add_effect(actor, "effect_changeling_spring_healing_increase_while_outside", dur)
    if creature_outside(actor) then
        core.msg("You feel a warm sensation spread over your entire body.", "good", actor)
    end
end

local function clear_spring_sleepiness(actor)
    local snap = core.char_snap(actor)
    local sleepiness = (snap and snap.needs and snap.needs.sleepiness) or 0
    if sleepiness >= 1 then
        local delta = (50 + (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SPRING") * 12)) * services.random.native_float(0.5, 1.5)
        core.set_char_val_extra(actor, "sleepiness", delta, "-=")
        core.msg("Your tiredness just seems to fall away.", "good", actor)
    end
    if core.char_val_extra(actor, "sleep_deprivation") >= 1 then
        local delta = (100 + (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SPRING") * 24)) * services.random.native_float(0.5, 1.5)
        core.set_char_val_extra(actor, "sleep_deprivation", delta, "-=")
    end
    local after_snap = core.char_snap(actor)
    if ((after_snap and after_snap.needs and after_snap.needs.sleepiness) or 0) < 0 then
        core.set_char_val_extra(actor, "sleepiness", 0, "=")
    end
    if core.char_val_extra(actor, "sleep_deprivation") < 0 then
        core.set_char_val_extra(actor, "sleep_deprivation", 0, "=")
    end
end

local function extinguish_ring_of_flames_on_kill(actor, target)
    if not target then
        return false
    end
    if core.has_effect(actor, "effect_changeling_summer_ring_of_flames")
        or core.has_effect(target, "effect_changeling_summer_ring_of_flames_enemy") then
        core.transform_radius(actor, 12, "ter_changeling_summer_remove_ring_fire")
        core.remove_effect(actor, "effect_changeling_summer_ring_of_flames")
        core.msg("As your enemy collapses, the ring of flames gutters and dies.", "mixed", actor)
    end
    return true
end

local function is_fair_folk(p)
    return core.has_any_trait(core.resolve_actor(p), FAIR_FOLK_TRAITS)
end

hooks.override("dda:character_needs.you_are_fair_folk", {
    run = is_fair_folk,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_global_set_season_for_jmath",
    kind = "action",
    params = {},
    run = function()
        local code = SEASON_CODES[current_season_id()]
        if code then
            core.set_global("global_what_is_the_season", code)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_no_casting_other_glamours_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.add_effect(core.resolve_actor(p), "effect_changeling_using_glamour_removes_checker", -1)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_noble_movement_buffs",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p)
        if core.is_npc(actor) then
            local src = caster or actor
            local traits = core.sum_traits_cat(src, "FAIR_FOLK_NOBLE", "ALL")
            local skill = core.skill(src, "gramarye")
            core.set_var(actor, "glamoured_changeling_noble_traits", traits)
            core.set_var(actor, "glamoured_deduction_movement_buff", skill)
            local dur = services.random.native_float((traits * 5.5) + (skill * 39) + 225, (traits * 12.3) + (skill * 89) + 691)
            core.add_effect(actor, "effect_changeling_noble_movement_buffs_ally", dur)
            return true
        end
        core.msg("Your stretch your limbs and bounce on your heels.", "neutral", actor)
        local traits = core.sum_traits_cat(actor, "FAIR_FOLK_NOBLE", "ALL")
        local skill = core.skill(actor, "gramarye")
        local dur = services.random.native_float((traits * 5.5) + (skill * 39) + 225, (traits * 12.3) + (skill * 89) + 691)
        core.add_effect(actor, "effect_changeling_noble_movement_buffs", dur)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_noble_right_of_passage_deactivate_future",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.deactivate_trait(core.resolve_actor(p), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE")
        return true
    end,
})

for _, hook_id in ipairs({
    "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_melee_monster",
    "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_ranged_monster",
}) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        when = function(p)
            local actor = core.resolve_actor(p)
            return core.has_trait_bool(actor, "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS")
                and creature_has_any_species(core.resolve_target(p), RIGHT_OF_PASSAGE_SPECIES)
        end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not (core.has_trait_bool(actor, "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS")
                and creature_has_any_species(core.resolve_target(p), RIGHT_OF_PASSAGE_SPECIES)) then
                return false
            end
            core.add_effect(actor, "effect_changeling_noble_broken_right_of_passage", 3600)
            core.schedule(1, "xedra:changeling_courts.changeling_noble_right_of_passage_deactivate_future", { actor = actor })
            return true
        end,
    })
end

hooks.define({
    id = "xedra:changeling_courts.noble_goblin_fruit",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.species_nearby(actor, { "CHANGELING", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE" }, 30) >= 1
            or core.chars_nearby(actor, 30, "any") >= 1 then
            core.spawn_item(actor, "spell_spawned_goblin_fruit_noble", 1, true, false)
            return true
        end
        core.msg("You must be near humans or Fae to call forth a goblin fruit.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_changeling_set_yrax_attention_variable",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local target = core.resolve_target(p)
        if target then
            core.set_var(target, "general_yrax_u_met_apeirohedra", "yes")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_healing_increase_while_outside_apply_effect",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        apply_spring_outside_healing(core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_healing_increase_while_outside_initiate",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.is_avatar(actor) then
            weather_glamour.set_changeling_glamour_duration(actor, actor, "CHANGELING_SEASONAL_MAGIC_SPRING", 846.12, 129.52, 185.42, 1685.24, 348.15, 498.51)
            apply_spring_outside_healing(actor)
            return true
        end
        local caster = core.resolve_target(p) or actor
        core.set_var(actor, "spring_magic_spell_count", core.spell_count(caster, "CHANGELING_SEASONAL_MAGIC_SPRING"))
        core.set_var(actor, "spring_magic_deduction_level", core.skill(caster, "gramarye"))
        weather_glamour.set_changeling_glamour_duration(actor, caster, "CHANGELING_SEASONAL_MAGIC_SPRING", 846.12, 129.52, 185.42, 1685.24, 348.15, 498.51)
        apply_spring_outside_healing(actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_minor_restore_stamina_and_pain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.char_terrain_has_flag(actor, "PLOWABLE") or core.char_terrain_id(actor) == "t_forestfloor" then
            if actor then
                services.characters.adjust(actor, { pain = -math.floor(services.random.native_int(0, core.round_half_away(2)) + 1) })
            end
            local delta = 1000 + (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SPRING") * 30) - (core.skill(actor, "gramarye") * 25)
            core.set_char_val_extra(actor, "stamina", delta, "+=")
            core.transform_pos_radius(core.creature_pos(actor), 0, "ter_changeling_spring_verdant_vitality")
            return true
        end
        core.msg("You need to be standing on vegetation to drawn on its vitality.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        clear_spring_sleepiness(core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_remove_fatigue_and_sleep_deprivation_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if current_season_id() ~= "autumn" then
            clear_spring_sleepiness(actor)
            return true
        end
        if creature_outside(actor) and not services.gameplay.environment.is_night() then
            clear_spring_sleepiness(actor)
        else
            core.msg("During the autumn, you must be outdoors and in sunlight to shed your tiredness", "bad", actor)
        end
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_summon_flower_warriors",
    kind = "action",
    params = {
        actor = "creature?",
        target_pos = "tripoint?",
        changeling_spring_summon_flower_warriors_location = "tripoint?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, actor, "CHANGELING_SEASONAL_MAGIC_SPRING", 30.51, 5.1, 9.52, 75.12, 12.04, 21.85)
        core.msg("Select foliage.", "neutral", actor)
        local loc = p and (p.target_pos or p.changeling_spring_summon_flower_warriors_location) or choose_square(actor, "Select foliage.", 10)
        if not loc then
            core.msg("Canceled", "neutral", actor)
            return true
        end
        if not pos_has_any_terrain_flag(loc, FLOWER_WARRIOR_TER_FLAGS) then
            core.msg("You must spin the daffodil warriors out of greenery.", "bad", actor)
            return true
        end
        local origin = core.creature_pos(actor)
        local gid = core.safe_id("monster", "mon_fetch_daffodil_warrior_player") or core.safe_id("monster_group", "mon_fetch_daffodil_warrior_player")
        if origin and gid then
            local count = math.floor(math.min(1 + (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.1) + (core.skill(actor, "gramarye") * 0.3), 16))
            local season_mult = (global_season_num() == 3) and 0.6 or 1
            local life = math.floor(services.random.native_float(lo, hi) * season_mult)
            local sr = services.spawns.population(gid, origin, {
                count = count,
                min_radius = 1,
                max_radius = 4,
                lifespan = services.time.duration_from_turns(life),
            })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                core.msg("The foliage grows and sprouts in a flash and a daffodil warrior steps forth.", "warning", actor)
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_spring_summon_rain_shower",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (creature_outside(actor) and core.weather_val("temperature") > FREEZING_KELVIN) then
            core.msg("You must be outside and the temperature must be above freezing to call the rains.", "bad", actor)
            return false
        end
        if core.var_num(actor, "weather_change_limit") == 3 then
            core.msg("You unweave the glamour controlling the weather.", "good", actor)
            core.set_var(actor, "weather_change_limit", 0)
            core.remove_effect(actor, "effect_controlling_weather")
            core.remove_effect(actor, "effect_controlling_weather_lightningstorm")
        else
            local mastery = formulas.selkie_has_weather_mastery(actor)
            weather_glamour.begin_weather_stage_control(actor, {
                limit = 3,
                stage_lo = 45 / mastery,
                stage_hi = 150 / mastery,
                weather_effect = "effect_controlling_weather_rains",
                message = "You spin some glamour into the skies.",
                glamour = {
                    school = "CHANGELING_SEASONAL_MAGIC_SPRING",
                    lo_base = 556.53, lo_spell = 146.77, lo_skill = 267.49,
                    hi_base = 1256.5, hi_spell = 205.48, hi_skill = 687.4,
                    mult = mastery,
                },
            })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_absorb_strength_initiate",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return not core.has_effect(core.resolve_actor(p), "effect_changeling_summer_absorb_strength")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p)
        if core.has_effect(actor, "effect_changeling_summer_absorb_strength") then
            return false
        end
        if core.has_species(actor, "ROBOT") or core.has_species(actor, "ROBOT_FLYING") then
            core.msg("You touch the machine but nothing happens.  What strength it possesses is not amenable to removal.", "bad", caster or actor)
            return true
        end
        local src = caster or actor
        core.set_var(actor, "changeling_gramarye_tracker", core.skill(src, "gramarye"))
        core.set_var(actor, "changeling_summer_glamour_tracker", core.spell_count(src, "CHANGELING_SEASONAL_MAGIC_SUMMER"))
        local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, src, "CHANGELING_SEASONAL_MAGIC_SUMMER", 80.64, 13.51, 45.08, 140.85, 30.12, 99.81)
        core.add_effect(actor, "effect_changeling_summer_absorb_strength", services.random.native_float(lo, hi))
        if caster then
            core.add_effect(caster, "effect_changeling_summer_absorb_strength_self", services.random.native_float(lo, hi))
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_end",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.remove_item(actor, "integrated_riastrad_item")
        local kcal = 500 * ((global_season_num() == 4) and 2 or 1)
        core.adjust_calories(actor, kcal, "-=", false)
        core.adjust_calories(actor, kcal, "+=", true)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local lo, hi = compute_glamour_bounds(actor, "CHANGELING_SEASONAL_MAGIC_SUMMER", 38.45, 6.05, 12.85, 153.15, 14.05, 23.54)
        local dur = services.random.native_float(lo, hi)
        core.add_effect(actor, "effect_changeling_summer_combat_prowess_powerful_buff", dur)
        core.add_effect(actor, "effect_changeling_summer_combat_prowess_powerful_buff", dur)
        core.spawn_item(actor, "integrated_riastrad_item", 1, false, true)
        core.schedule(math.floor(dur), "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_end", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_create_thunderstorm_end",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return core.global_num("magic_weather_lightning") == 1
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("magic_weather_lightning") ~= 1 then
            return false
        end
        core.set_var(actor, "weather_change_limit", 0)
        core.remove_effect(actor, "effect_controlling_weather")
        core.remove_effect(actor, "effect_controlling_weather_lightningstorm")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_create_thunderstorm_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (creature_outside(actor) and core.weather_val("temperature") > FREEZING_KELVIN) then
            core.msg("You must be outside and the temperature must be above freezing to summon a thunderstorm.", "bad", actor)
            return false
        end
        if core.var_num(actor, "weather_change_limit") == 6 then
            core.msg("You have already enchanted the weather.  Now you must wait until it runs its course.", "mixed", actor)
        else
            local mastery = formulas.selkie_has_weather_mastery(actor)
            weather_glamour.begin_weather_stage_control(actor, {
                limit = 6,
                stage_lo = 60 / mastery,
                stage_hi = 180 / mastery,
                weather_effect = "effect_controlling_weather_lightningstorm",
                glamour = {
                    school = "CHANGELING_SEASONAL_MAGIC_SUMMER",
                    lo_base = 428.1, lo_spell = 112.9, lo_skill = 205.76,
                    hi_base = 897.5, hi_spell = 249.16, hi_skill = 491.07,
                    mult = mastery,
                },
            })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_gain_stay_awake_in_sunlight_effect",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        return p ~= nil and p.effect == "effect_changeling_summer_stay_awake_in_sunlight"
    end,
    run = function(p)
        if not (p and p.effect == "effect_changeling_summer_stay_awake_in_sunlight") then
            return false
        end
        local actor = core.resolve_actor(p)
        local delta = (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SUMMER") * -20) + (core.skill(actor, "gramarye") * -45)
        core.set_char_val_extra(actor, "sleep_deprivation", delta, "+=")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_light_fire_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if current_season_id() ~= "winter" then
            hooks.call("xedra:hedge_magic.hedge_light_fire", { actor = actor })
            core.msg("You gesture and summon up a burst of fiery heat.", "neutral", actor)
            return true
        end
        if services.random.native_probability(50 + core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_SUMMER"), 100) then
            hooks.call("xedra:hedge_magic.hedge_light_fire", { actor = actor })
            core.msg("You gesture and summon up a burst of fiery heat.", "neutral", actor)
        else
            core.msg("You gesture but nothing happens.", "bad", actor)
        end
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_light_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_changeling_summer_light_spell") then
            local winter = global_season_num() == 4
            local lo, hi = weather_glamour.set_changeling_glamour_duration(
                actor, actor, "CHANGELING_SEASONAL_MAGIC_SUMMER",
                256.97, 67.91, 162.5, 615.27, 165.31, 486.15,
                winter and 0.6 or 1, winter and 0.4 or 1
            )
            core.add_effect(actor, "effect_changeling_summer_light", services.random.native_float(lo, hi))
            core.msg("A flickering red-orange wisp of light kindles near your shoulder.", "neutral", actor)
            return true
        end
        core.remove_effect(actor, "effect_changeling_summer_light")
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_powerful_sunlight_aura_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "blind") then
            core.add_effect(actor, "blind", 60)
        end
        if core.has_flag(actor, "SUNDEATH") then
            core.set_char_val_extra(actor, "morale", 200, "-=")
            core.cast_spell(actor, "changeling_summer_powerful_sunlight_spell_sundeath_self_damage", false, { hit_self = true })
            core.msg("The <u_name> is seared by the brilliant light!", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_powerful_sunlight_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, actor, "CHANGELING_SEASONAL_MAGIC_SUMMER", 5.95, 1.52, 2.51, 15.2, 3.82, 6.01)
        core.add_effect(actor, "effect_changeling_summer_powerful_sunlight", services.random.native_float(lo, hi))
        core.msg("You blaze with brilliant light.", "good", actor)
        core.cast_spell(actor, "changeling_summer_powerful_sunlight_spell_aura_effects", false, nil)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_protect_from_hot_weather",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p) or actor
        local lo, hi = compute_glamour_bounds(caster, "CHANGELING_SEASONAL_MAGIC_SUMMER", 766.28, 144.96, 295.21, 1694.85, 455.08, 1168.05)
        core.set_var(actor, "summer_spell_count", core.spell_count(caster, "CHANGELING_SEASONAL_MAGIC_SUMMER"))
        core.set_var(actor, "gramarye_for_spells", core.skill(caster, "gramarye"))
        core.add_effect(actor, "effect_changeling_summer_protect_from_hot_weather", services.random.native_float(lo, hi))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_ring_of_flames_check_movement",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return not core.has_effect(actor, "effect_changeling_summer_ring_of_flames_limiter")
            and core.has_effect(actor, "effect_changeling_summer_ring_of_flames")
            and core.char_in_field(actor, "fd_fire")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (not core.has_effect(actor, "effect_changeling_summer_ring_of_flames_limiter")
            and core.has_effect(actor, "effect_changeling_summer_ring_of_flames")
            and core.char_in_field(actor, "fd_fire")) then
            return false
        end
        core.remove_effect(actor, "effect_changeling_summer_ring_of_flames")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_ring_of_flames_continuous",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_changeling_summer_ring_of_flames")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_changeling_summer_ring_of_flames") then
            return false
        end
        local near_fire = core.find_location(actor, nil, nil, { kind = "field", id = core.safe_id("field", "fd_fire") }, { target_max_radius = 5 })
        if near_fire and core.pos_in_field(near_fire, "fd_fire") then
            core.add_effect(actor, "effect_changeling_summer_ring_of_flames", 11)
        else
            core.remove_effect(actor, "effect_changeling_summer_ring_of_flames")
            core.transform_radius(actor, 10, "ter_changeling_summer_remove_ring_fire")
        end
        core.schedule(10, "xedra:changeling_courts.changeling_summer_ring_of_flames_continuous", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_ring_of_flames_initiate",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p)
        if not caster then
            return false
        end
        if core.has_effect(caster, "effect_changeling_summer_ring_of_flames") then
            core.remove_effect(caster, "effect_changeling_summer_ring_of_flames")
            core.remove_effect(actor, "effect_changeling_summer_ring_of_flames_enemy")
            core.transform_radius(caster, 12, "ter_changeling_summer_remove_ring_fire")
            return false
        end
        core.add_effect(caster, "effect_changeling_summer_ring_of_flames_limiter", 1)
        core.add_effect(caster, "effect_changeling_summer_ring_of_flames", 11)
        core.add_effect(actor, "effect_changeling_summer_ring_of_flames_enemy", 600)
        local both_outside = creature_outside(actor) and creature_outside(caster)
        if both_outside then
            local spell_id = (global_season_num() == 2)
                and "changeling_summer_ring_of_flames_actual_flames_summer_spell"
                or "changeling_summer_ring_of_flames_actual_flames_non_summer_spell"
            core.creature_cast_spell(caster, spell_id, { hit_self = true })
            core.transform_radius(caster, 5, "ter_changeling_summer_remove_ring_fire")
            core.msg("A ring of flames springs up around you!", "neutral", caster)
        else
            core.msg("You must be outside to call up the ring of champions.", "bad", caster)
        end
        core.schedule(10, "xedra:changeling_courts.changeling_summer_ring_of_flames_continuous", { actor = caster })
        return true
    end,
})

for _, hook_id in ipairs({
    "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_monster",
    "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_npc",
}) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        when = function(p)
            return core.resolve_target(p) ~= nil
        end,
        run = function(p)
            return extinguish_ring_of_flames_on_kill(core.resolve_actor(p), core.resolve_target(p))
        end,
    })
end

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_run_for_long_periods",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.add_effect(actor, "effect_changeling_summer_run_for_long_periods", 2)
        core.schedule(1, "xedra:changeling_courts.changeling_no_casting_other_glamours_checker", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_run_for_long_periods_continuance",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_changeling_summer_run_for_long_periods") and p and p.movement_mode == "run" then
            local dur = core.effect_dur(actor, "effect_changeling_summer_run_for_long_periods", "")
            core.add_effect(actor, "effect_changeling_summer_run_for_long_periods", (dur < 2) and 2 or 1)
            return true
        end
        core.remove_effect(actor, "effect_changeling_summer_run_for_long_periods")
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_sun_glasses_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, actor, "CHANGELING_SEASONAL_MAGIC_SUMMER", 580.52, 109.82, 223.65, 1185.21, 318.25, 816.82)
        core.add_effect(actor, "effect_changeling_summer_sun_glasses", services.random.native_float(lo, hi))
        core.spawn_item(actor, "changeling_summer_sunglasses", 1, false, true)
        core.msg("The intensity of nearby light grows muted.", "neutral", actor)
        return true
    end,
})

hooks.override("dda:character_needs.sunrise_morale_overrides", {
    run = function(p)
        local actor = core.resolve_actor(p)
        return not core.has_any_trait(actor, {
            "VAMPIRE",
            "LILIN_TRAITS",
            "DHAMPIR_WEAKNESS_SUN_SENSITIVITY",
            "CHANGELING_COURT_WINTER",
        })
    end,
})

hooks.override("dda:character_needs.sunset_morale_overrides", {
    run = function(p)
        local actor = core.resolve_actor(p)
        return not core.has_any_trait(actor, { "VAMPIRE", "LILIN_TRAITS" })
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_summer_sun_glasses_remover",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        return p ~= nil and p.effect == "effect_changeling_summer_sun_glasses"
    end,
    run = function(p)
        if not (p and p.effect == "effect_changeling_summer_sun_glasses") then
            return false
        end
        core.remove_item(core.resolve_actor(p), "changeling_summer_sunglasses")
        return true
    end,
})
