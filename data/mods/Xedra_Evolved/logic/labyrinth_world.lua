local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local services = ccb.services

local core = require("logic.shared.core")
local wg = require("logic.shared.weather_glamour")

local function is_mom_nether_school_match(actor, school)
    local mom_id = "mom:nether_attunement.spellcasting_finish_trait_and_school_list"
    if type(hooks.provider_info) == "function" and hooks.provider_info(mom_id) ~= nil then
        return hooks.query(mom_id, { actor = actor, school = school }) == true
    end
    return transition.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", { actor = actor, school = school }) == true
end

local function resolve_monster(p)
    local t = type(p) == "table" and p.target or nil
    if t then
        local ts = core.creature_snap(t)
        if ts and ts.kind == "monster" then return t end
    end
    local a = type(p) == "table" and p.actor or nil
    if a then
        local as = core.creature_snap(a)
        if as and as.kind == "monster" then return a end
    end
    return t or a
end

local function resolve_character(p)
    local a = type(p) == "table" and p.actor or nil
    if a and core.char_snap(a) then return a end
    local t = type(p) == "table" and p.target or nil
    if t and core.char_snap(t) then return t end
    return core.resolve_actor(p)
end

local function is_portal_storm_weather(w)
    return w == "portal_storm" or w == "early_portal_storm"
end

local function is_can_see_outside(actor)
    local snap = core.char_snap(actor)
    local senses = snap and snap.senses
    local cr = snap and snap.creature
    return (senses == nil or senses.can_see ~= false) and (cr ~= nil and cr.outside == true)
end

local function apply_book_lies_morale(actor)
    local penalty = (-3) * core.skill(actor, "deduction")
    core.set_global("morale_book_lies", penalty)
    core.add_morale(actor, "morale_book_lies", penalty, penalty, 1800, 900)
end

local ANATHEMA_WITHDRAW_OM_LOCS = {
    { "church_1", 5 }, { "church_2ndfloor_1", 5 }, { "church_3rdfloor_1", 5 }, { "church_roof_1", 5 },
    { "rural_church_parking", 5 }, { "rural_church", 5 }, { "rural_church_basement", 5 },
    { "rural_church_steeple", 5 }, { "rural_church_steeple_roof", 5 },
    { "cathedral_7_NW", 5 }, { "cathedral_7_NE", 5 }, { "cathedral_6_NW", 5 }, { "cathedral_6_NE", 5 },
    { "cathedral_5_NW", 5 }, { "cathedral_5_NE", 5 }, { "cathedral_4_NW", 5 }, { "cathedral_4_NE", 5 },
    { "cathedral_3_NW", 5 }, { "cathedral_3_NE", 5 }, { "cathedral_3_SW", 5 }, { "cathedral_3_SE", 5 },
    { "cathedral_2_NW", 5 }, { "cathedral_2_NE", 5 }, { "cathedral_2_SW", 5 }, { "cathedral_2_SE", 5 },
    { "cathedral_1_NW", 5 }, { "cathedral_1_NE", 5 }, { "cathedral_1_SW", 5 }, { "cathedral_1_SE", 5 },
    { "cathedral_b_NW", 5 }, { "cathedral_b_NE", 5 }, { "cathedral_b_SW", 5 }, { "cathedral_b_SE", 5 },
    { "synagogue", 5 }, { "synagogue_roof", 5 }, { "synagogue_upper_roof", 5 },
    { "generic_river_bank", 3 }, { "generic_river", 3 }, { "river_center", 3 }, { "river", 3 },
    { "river_c_not_ne", 3 }, { "river_c_not_nw", 3 }, { "river_c_not_se", 3 }, { "river_c_not_sw", 3 },
    { "lake_shore", 3 }, { "lake_surface", 3 }, { "ocean", 3 }, { "ocean_shore", 3 },
    { "ocean_surface", 3 }, { "ocean_bed", 3 }, { "ocean_water_cube", 3 },
}

local function anathema_should_withdraw(actor)
    if core.mons_nearby(actor, { "mon_vampire_anathema" }, 60) <= 0 then return false end
    if not services.gameplay.environment.is_night() or core.mons_nearby(actor, { "mon_vampire_anathema" }, 55) == 0 then
        return true
    end
    for _, entry in ipairs(ANATHEMA_WITHDRAW_OM_LOCS) do
        if core.near_om_loc(actor, entry[1], entry[2]) then return true end
    end
    return false
end

local function check_anathema_phase(actor, effect_id, hp_cap, spell_id, msg)
    if not core.has_effect(actor, effect_id) and core.char_hp(actor, "ALL", false) < hp_cap then
        core.cast_spell(actor, spell_id, false)
        core.msg(msg, "bad", actor)
        return true
    end
    return false
end

local RAIN_WEATHER_IDS = {
    weather_light_drizzle = true, weather_drizzle = true, weather_rain = true,
    weather_rainstorm = true, weather_thunder = true, weather_lightning = true,
    magic_weather_light_drizzle = true, magic_weather_drizzle = true, magic_weather_rain = true,
    magic_weather_rainstorm = true, magic_weather_thunder = true, magic_weather_lightning = true,
}

local WRAITH_ENC_OMTS = { "field", "forest", "forest_water" }

local MANA_TRAIT_SPELLS = {
    { prefix = "devil_tail", trait = "devil_tail", spell = "spell_devil_tail", mana_cost = 100, delay_mult = 900, continue_hook = "xedra:labyrinth_world.devil_tail_continue", gain_msg = "You feel like your spine stretched enormously.", active_msg = "Your devilish tail stretches and twists playfully.", fade_msg = "Your devil tail fades away." },
    { prefix = "ethereal_wings", trait = "ethereal_wings", spell = "spell_ethereal_wings", mana_cost = 200, delay_mult = 500, continue_hook = "xedra:labyrinth_world.ethereal_wings_continue", gain_msg = "<color_white>Ethereal</color> wings grow from your back.", active_msg = "The wings behind you grow slightly more transparent, but they quickly revert back to normal.", fade_msg = "The wings behind you fade out of existence." },
    { prefix = "karma_arms", trait = "karma_arms", spell = "spell_karma_arms", mana_cost = 200, delay_mult = 500, continue_hook = "xedra:labyrinth_world.karma_arms_continue", active_msg = "The floating arms behind you slightly flicker, but they soon resume their steady glow.", fade_msg = "The cyan arms grow dim and finally disappear.", skip_initiate = true },
    { prefix = "stalker_eyes", trait = "stalker_eyes", spell = "spell_stalker_eyes", mana_cost = 200, delay_mult = 1300, continue_hook = "xedra:labyrinth_world.stalker_eyes_continue", gain_msg = "Your vision grows dark for a moment, but a second later a whole new world is revealed under your eyes.", active_msg = "Your sight darkens for a second, but it quickly turns back.", fade_msg = "The great new world visible to your eyes disappears." },
}

local KARMA_ARM_PARTS = { "karma_arm_up_r", "karma_arm_up_l", "karma_arm_lw_r", "karma_arm_lw_l" }
local KARMA_ARM_EFFECTS = { "bleed", "infected", "bite" }

local TROLL_CLUB_BY_SIZE = {
    [1] = { downed = { 1, 0, 2, 5 }, stunned = { 1, 0, 2, 5 } },
    [2] = { downed = { 1, 0, 2, 4 }, stunned = { 1, 4, 1, 4 } },
    [3] = { downed = { 1, 2, 1, 4 }, stunned = { 2, 4, 1, 3 } },
    [4] = { downed = { 2, 2, 1, 3 }, stunned = { 3, 4, 1, 2 } },
    [5] = { stunned = { 4, 4, 1, 2 } },
}

local YUGG_CORPSE_DROPS = {
    [0] = { msg = "As it stops moving, the creature quickly begins to darken and turn translucent, shattering like glass soon after." },
    [1] = { item = "corpse_yugg_rubber", msg = "As it stops moving, the creature's skin turns darker and it falls limp like a pool noodle." },
    [2] = { item = "corpse_yugg_mutflesh", msg = "As it stops moving, the creature seems to lose all detail and falls limply on the ground with a wet thud." },
    [3] = { item = "corpse_yugg_jade", msg = "As it stops moving, the creature seems to stiffen as it skins seems to harden and take a form not dissimilar to stone." },
    [4] = { emit = "emit_fog_plume", msg = "As it falls to the ground, strands of fog seem to tear away from the corpse.  The giant worm dissolves in the air in front of your eyes." },
}

hooks.define({
    id = "xedra:labyrinth_world.activate_anathema", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "BLOOD_DRINKER") and core.global_num("Anathema_Activated") < 1 then
            core.set_global("Anathema_Ready", 1)
            core.set_global("Anathema_Activated", 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.anathema_check_for_later", kind = "action", params = { actor = "creature?" },
    run = function(p)
        return check_anathema_phase(core.resolve_actor(p), "effect_anathema_final_form", 100, "VAMPIRE_ANATHEMA_FINAL_FORM", "The vampiric anathema accelerates to the point your eyes struggle to follow and heal their wounds as shadows surround their body!")
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.anathema_check_for_start", kind = "action", params = { actor = "creature?" },
    run = function(p)
        return check_anathema_phase(core.resolve_actor(p), "effect_anathema_battle_started", 200, "VAMPIRE_ANATHEMA_STARTS_BATTLE", "The vampiric anathema's movements are much quicker now!")
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.anathema_buff_on_hit", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        check_anathema_phase(actor, "effect_anathema_battle_started", 200, "VAMPIRE_ANATHEMA_STARTS_BATTLE", "The vampiric anathema's movements are much quicker now!")
        check_anathema_phase(actor, "effect_anathema_final_form", 100, "VAMPIRE_ANATHEMA_FINAL_FORM", "The vampiric anathema accelerates to the point your eyes struggle to follow and heal their wounds as shadows surround their body!")
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.anathema_withdraws_for_now", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not anathema_should_withdraw(actor) then return false end
        core.set_global("Anathema_Ready", 1)
        core.add_effect(actor, "blind_no_msg", 0)
        core.msg("The Anathema vanishes in a fine mist", "good", actor)
        local anathema_gid = core.safe_id("monster", "mon_vampire_anathema")
        local loc = core.find_location(actor, nil, nil, anathema_gid and { kind = "monster", id = anathema_gid } or nil, { target_min_radius = 0, target_max_radius = 60 })
        if loc then core.set_global("Vampire_Anathema", loc) end
        local vp = core.global_tripoint("Vampire_Anathema")
        local mon = nil
        if vp and anathema_gid then
            local mr = services.monsters.nearby(vp, 0, { anathema_gid })
            mon = mr.ok and mr.value and mr.value[1] or nil
        end
        transition.call_eoc("EOC_BANISH_TARGET_MONSTER", { actor = actor, target = mon })
        core.msg("…but they will come back.", "bad", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.book_lies_nightmares", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.vitamin(actor, "xedra_knowing_lies") >= 500 then
            services.messages.add(services.snippets.native_random("nightmares_book_lies") or "", "bad")
            apply_book_lies_morale(actor)
            return true
        end
        return false
    end,
})

for _, spec in ipairs(MANA_TRAIT_SPELLS) do
    hooks.define({
        id = spec.continue_hook, kind = "action", params = { actor = "creature?" },
        run = function(p) return wg.continue_mana_trait_spell(core.resolve_actor(p), spec) end,
    })
    if not spec.skip_initiate then
        hooks.define({
            id = "xedra:labyrinth_world." .. spec.prefix .. "_initiate", kind = "action", params = { actor = "creature?" },
            run = function(p) return wg.toggle_mana_trait_spell(core.resolve_actor(p), spec) end,
        })
    end
end

hooks.define({
    id = "xedra:labyrinth_world.karma_arms_initiate", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "karma_arms") then
            core.msg("Ethereal, transparent arms appear behind your shoulders and <color_cyan>glow</color>.", "good", actor)
            core.grant_trait(actor, "karma_arms")
            core.schedule(math.floor((core.spell_level(actor, "spell_karma_arms") + 1) * 500), "xedra:labyrinth_world.karma_arms_continue", { actor = actor })
            return true
        end
        for _, bp in ipairs(KARMA_ARM_PARTS) do
            core.set_char_hp(actor, bp, 150, "+=")
            for _, eff in ipairs(KARMA_ARM_EFFECTS) do core.remove_effect(actor, eff, bp) end
        end
        core.lose_trait(actor, "karma_arms")
        core.msg("The cyan arms grow dim and finally disappear.", "neutral", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.portal_storm_condition_flag_portal_proof", kind = "query", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        return (not core.worn_has_flag(actor, "PORTAL_PROOF")) and (not core.has_flag(actor, "MAGICAL_MIND_PROTECTION"))
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.thornhound_death", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local pos = core.creature_pos(resolve_monster(p))
        if pos then core.transform_pos_radius(pos, 2, "ter_arvore_summoned_brambles") end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_getting_hit_while_using_ethereal_wings", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "ethereal_wings") then
            local lvl = math.min(core.spell_level(actor, "spell_ethereal_wings"), 40)
            if not services.random.native_probability(lvl, 50) then
                core.lose_trait(actor, "ethereal_wings")
                core.msg("The wings behind you fade out of existence!", "bad", actor)
            else
                core.msg("Your ethereal wings flicker out of existence for just a moment.", "mixed", actor)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_getting_hit_while_using_nether_sorcery_wind_dodge", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_xe_nether_sorcery_wind_dodge_shell") then
            if services.random.native_probability(1, 4) then
                local cs = core.creature_snap(actor)
                local mg = core.safe_id("monster", "mon_flying_polyp") or core.safe_id("monster_group", "mon_flying_polyp")
                if cs and mg then
                    local sr = services.spawns.population(mg, cs.position, {
                        count = 1, max_radius = 3,
                        lifespan = { minimum = services.time.duration_from_turns(2592000), maximum = services.time.duration_from_turns(5184000) },
                    })
                    if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                        core.msg("You hear a tuneless piping sound!", "warning", actor)
                    end
                end
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_kreck_death", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local mon = resolve_monster(p)
        local death_loc = core.creature_pos(mon)
        if death_loc and services.random.native_int(0, 10) >= 9 then
            core.spawn_world_item(death_loc, "kreck_loot_star_stone", 1)
        end
        if mon then services.characters.emit(mon, "emit_kreck_death_stones", 1) end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_nether_sorcery_requires_unlock_setup", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_any_trait(actor, { "XE_NO_NETHER_SORCERY", "XE_NETHER_SORCERY" }) then
            return core.deact_char(actor, "eoc_deact:EOC_XE_NETHER_SORCERY_REQUIRES_UNLOCK_SETUP")
        end
        core.grant_trait(actor, "XE_NO_NETHER_SORCERY")
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_nether_sorcery_resonance_consequences", kind = "action", params = { actor = "creature?", school = "string?", difficulty = "number?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local school = type(p) == "table" and p.school or ""
        if not (services.gameplay.mods.is_loaded("mindovermatter") and school == "XE_NETHER_SORCERY") then return false end
        local diff = (type(p) == "table" and tonumber(p.difficulty)) or 0
        local consequence_dur = (diff * 25) * services.random.native_float(0.66, 1.33)
        core.add_effect(actor, "effect_xe_nether_resonance_consequences", consequence_dur)
        if services.random.native_probability(diff, 400) then
            core.add_effect(actor, "attention", (diff * 250) * services.random.native_float(0.66, 1.33))
        end
        if services.random.native_probability(diff, 1000) then
            core.add_effect(actor, "taint", (diff * 250) * services.random.native_float(0.66, 1.33))
        end
        if is_mom_nether_school_match(actor, school)
            and core.vitamin(actor, "vitamin_psionic_drain") ~= 0
            and services.random.native_probability(consequence_dur, 1000)
        then
            core.adjust_vitamin(actor, "vitamin_psionic_drain", (diff / 10) * services.random.native_float(0.66, 1.33), "+=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_nether_sorcery_summon_kreck_pack", kind = "action", params = { actor = "creature?", target = "tripoint?", summoning_loc = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local summoning_loc = type(p) == "table" and (p.summoning_loc or p.target) or nil
        core.msg("Call the hounds", "neutral", actor)
        if summoning_loc ~= nil then
            local cs = core.creature_snap(actor)
            local mg = core.safe_id("monster", "mon_xe_kreck_summoned") or core.safe_id("monster_group", "mon_xe_kreck_summoned")
            if cs and mg then
                local lvl = core.spell_level(actor, "xe_nether_sorcery_summon_kreck_pack")
                local sr = services.spawns.population(mg, cs.position, {
                    count = math.floor((lvl * 0.6) + 3), max_radius = 3,
                    lifespan = services.time.duration_from_turns(math.floor((lvl * 680) + 6800)),
                })
                if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                    core.msg("With a baying sound, otherworldly shapes appear!", "warning", actor)
                end
            end
        else
            core.msg("Canceled.", "neutral", actor)
        end
        local score = services.random.native_int(0, core.round_half_away(core.skill(actor, "deduction")))
            + services.random.native_int(0, core.round_half_away(core.spell_level(actor, "xe_nether_sorcery_summon_kreck_pack")))
            + services.random.native_int(0, 8) + services.random.native_int(0, 8)
            + (core.effect_intensity(actor, "effect_xe_nether_resonance_consequences") / 500)
        if score > 11 then
            core.cast_spell(actor, "xe_nether_sorcery_summoning_successful_control", false, summoning_loc and { target = summoning_loc } or nil)
        else
            core.msg("The things you called up resist your attempt to control them!", "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_nether_sorcery_weariness_cost", kind = "action", params = { actor = "creature?", school = "string?", difficulty = "number?", spell = "string?", success = "any?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if (type(p) == "table" and p.school or "") ~= "XE_NETHER_SORCERY" then return false end
        local diff = (type(p) == "table" and tonumber(p.difficulty)) or 0
        local cost = (6 * (diff * 0.4)) * math.max((30 - core.spell_level(actor, p.spell or "")) / 30, 0.5)
        core.set_var(actor, "spell_weariness_cost", cost)
        local succeeded = (type(p.success) == "boolean" and p.success) or (type(p.success) == "number" and p.success ~= 0)
        local delta = succeeded and cost or (cost / 2)
        core.adjust_calories(actor, delta, "-=", false)
        core.adjust_calories(actor, delta, "+=", core.global_num("true") ~= 0)
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_remove_ominous_fog_weather", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("xe_weather_ominous_fog_active") ~= 1 then return false end
        core.set_global("xe_weather_ominous_fog_active", 0)
        services.weather.request_update()
        if is_can_see_outside(actor) and not is_portal_storm_weather(core.weather_id()) then
            core.msg("As quickly as it appeared, the strange fog blows away on the wind.  Things are back to normal, for now.", "info", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_cause_ominous_fog_weather", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if is_portal_storm_weather(core.weather_id()) then return false end
        core.set_global("xe_weather_ominous_fog_active", 1)
        services.weather.request_update()
        if is_can_see_outside(actor) then
            core.msg("The fog shrouds everything, muffling sounds and making it almost impossible to distinguish anything in the distance.  You have a bad feeling about this.", "info", actor)
        end
        core.schedule(core.rand_int(43200, 259200), "xedra:labyrinth_world.xe_remove_ominous_fog_weather", {})
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_cause_ominous_fog_weather_warning", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if is_portal_storm_weather(core.weather_id()) then return false end
        core.schedule(core.rand_int(120, 300), "xedra:labyrinth_world.xe_cause_ominous_fog_weather", {})
        if is_can_see_outside(actor) then
            core.notice("Out of nowhere, a thick fog begins to rise, blanketing the distance in an obscuring white shroud.", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_ominous_fog_weather", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("xe_weather_ominous_fog_scenario") ~= 1
            and services.gameplay.environment.dimension() == "default"
            and services.random.native_probability(1, 5)
        then
            hooks.call("xedra:labyrinth_world.xe_cause_ominous_fog_weather_warning", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_randenc", kind = "action",
    params = { actor = "creature?", omt = "string?", map_update = "string?", map_removal = "string?", chance = "number?", days_till_spawn = "number?", random_enc_cond = "boolean?", trigger_msg_cond = "boolean?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local omt = type(p) == "table" and p.omt or nil
        local map_update = type(p) == "table" and p.map_update or nil
        local map_removal = type(p) == "table" and p.map_removal or nil
        local chance = type(p) == "table" and p.chance or nil
        local days_till_spawn = type(p) == "table" and p.days_till_spawn or nil
        if map_update and omt and map_removal and chance and days_till_spawn
            and services.random.native_probability(1, chance)
            and core.near_om_loc(actor, omt, 30)
            and (services.time.calendar().now.turns_since_cataclysm / 86400) >= days_till_spawn
            and core.time_since(core.var_num_opt(actor, "timer_xe_RandEnc"), 1) >= 86400
            and (p.random_enc_cond == true)
        then
            core.msg("Xedra Evolved random encounter has met its conditions.", "debug", actor)
            local loc = core.find_location(actor, omt, { z = 0, search_range = 30, min_distance = 3, random = true })
            if loc then
                core.set_global("XE_randenc_loc", loc)
                core.run_mapgen_update(loc, { map_update }, omt)
            end
            core.set_var(actor, "timer_xe_RandEnc", services.turn())
            core.set_global("XE_RandEnc", 1)
            core.set_global("XE_random_encounter_omt", omt)
            core.set_global("XE_random_encounter_map_remove", map_removal)
            if p.trigger_msg_cond == true then core.msg("<global_val:XE_RandEnc_Trigger_Message>", "info", actor) end
            return true
        end
        core.msg("Xedra Evolved random encounter has not met its conditions.", "debug", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.evolved_randenc_remove", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local om = core.global_str("XE_random_encounter_omt", "")
        if core.time_since(core.var_num_opt(actor, "timer_xe_RandEnc"), 1) > 7200 and not core.near_om_loc(actor, om, 2) and core.global_num("XE_RandEnc") == 1 then
            core.msg("Current random encounter is being removed.", "debug", actor)
            local pos = core.global_tripoint("XE_randenc_loc")
            local rem = core.global_str("XE_random_encounter_map_remove", "")
            if pos and rem ~= "" then core.run_mapgen_update(pos, { rem }, om) end
            core.set_global("XE_RandEnc", 0)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.randenc_march_lord_hunting_party", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("XE_RandEnc") ~= 0 then return false end
        core.msg("Xedra Evolved March Lord hunt encounter has triggered!", "debug", actor)
        core.set_global("XE_RandEnc_Trigger_Message", services.translate("You hear a low horn-call somewhere out in the fog."))
        hooks.call("xedra:labyrinth_world.xe_randenc", {
            actor = actor, omt = "field", map_update = "nest_RandEnc_March_Lord_Hunting_Party",
            map_removal = "nest_RandEnc_March_Lord_Hunting_Party_remove", chance = 15, days_till_spawn = 0,
            random_enc_cond = false, trigger_msg_cond = core.creature_z(actor) >= 0,
        })
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.randenc_roadstop_jotunn", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("XE_RandEnc") ~= 0 then return false end
        local cond = services.gameplay.environment.dimension() == "default" and services.time_snapshot().season_id ~= "winter"
        core.msg("Xedra Evolved Jotunn/Zebra encounter has triggered!", "debug", actor)
        core.set_global("XE_RandEnc_Trigger_Message", services.translate("You hear a sustained burst of gunfire somewhere in the distance."))
        hooks.call("xedra:labyrinth_world.xe_randenc", {
            actor = actor, omt = "s_gas_rural", map_update = "nest_RandEnc_ruralgas_jotunn",
            map_removal = "nest_RandEnc_jotunn_remove", chance = 10, days_till_spawn = 7,
            random_enc_cond = cond, trigger_msg_cond = core.creature_z(actor) >= 0,
        })
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.randenc_xe_wraiths_on_dark_nights", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("XE_RandEnc") ~= 0 then return false end
        local moon, w = core.moon_phase(), core.weather_id()
        local cond = services.gameplay.environment.is_night() and (moon == 0 or moon == 1 or moon == 7) and not RAIN_WEATHER_IDS[w]
        core.msg("Xedra Evolved wraiths encounter has triggered!", "debug", actor)
        core.set_global("XE_RandEnc_Trigger_Message", services.translate("A shadow seems to pass over the remnants of the moon."))
        local snap = core.char_snap(actor)
        local outside = snap and snap.creature and snap.creature.outside == true
        local omt = WRAITH_ENC_OMTS[services.random.native_int(0, 2) + 1]
        hooks.call("xedra:labyrinth_world.xe_randenc", {
            actor = actor, omt = omt, map_update = "nest_RandEnc_XE_Wraiths_On_Dark_Nights",
            map_removal = "nest_RandEnc_XE_Wraiths_On_Dark_Nights_remove", chance = omt == "field" and 15 or 20,
            days_till_spawn = 0, random_enc_cond = cond,
            trigger_msg_cond = outside and (moon == 1 or moon == 7) and (w == "sunny" or w == "clear"),
        })
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_shoggoth_death", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local mon = resolve_monster(p)
        if mon then services.characters.emit(mon, "emit_shoggoth_dissolution", 1) end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_troll_hits_you_with_giant_club", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = type(p) == "table" and p.target or core.resolve_actor(p)
        local rule = TROLL_CLUB_BY_SIZE[core.char_val_extra(victim, "size")]
        if rule then
            for _, eff_key in ipairs({ "downed", "stunned" }) do
                local spec = rule[eff_key]
                if spec and (spec[2] == 0 or services.random.native_int(0, spec[2]) >= spec[1]) then
                    core.add_effect(victim, eff_key, core.rand_int(spec[3], spec[4]))
                end
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.yugg_death", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local mon = resolve_monster(p)
        local death_loc, viewer = core.creature_pos(mon), resolve_character(p)
        local roll = services.random.native_int(0, 4)
        local drop = YUGG_CORPSE_DROPS[roll]
        if roll == 0 and death_loc then
            core.spawn_world_item(death_loc, "black_glass_shard", services.random.native_int(750, 2250))
        elseif roll == 3 and death_loc then
            core.spawn_world_item(death_loc, drop.item, 1)
            core.spawn_world_item(death_loc, "corpse_yugg_jade_fragments", services.random.native_int(1, 4))
        elseif drop and drop.item and death_loc then
            core.spawn_world_item(death_loc, drop.item, 1)
        elseif drop and drop.emit and mon then
            services.characters.emit(mon, drop.emit, 1)
        end
        if drop and viewer and services.creatures.player_can_see(viewer).value == true then
            core.msg(drop.msg, "info", viewer)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.discover_jotunn", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_exists(actor, "dialogue_exodii_seen_jotunn") then
            return core.deact_char(actor, "eoc_deact:EOC_discover_jotunn")
        end
        if core.mons_nearby(actor, { "mon_exodii_quad_jotunn" }, 60) >= 1 then
            core.set_var(actor, "dialogue_exodii_seen_jotunn", "yes")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_book_lies_carried", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_items(actor, "book_deduction_lies", 1, 0) then
            apply_book_lies_morale(actor)
            services.messages.add(services.snippets.native_random("XE_BOOK_LIES_CARRIED") or "", "neutral")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_book_lies_carried_no_tick_down", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_items(actor, "book_deduction_lies", 1, 0) then
            core.adjust_vitamin(actor, "xedra_knowing_lies", 1, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_day_messages", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if services.random.native_probability(1, 6) and not services.gameplay.environment.is_night() and is_can_see_outside(actor) and core.weather_id() == "clear" then
            services.messages.add(services.snippets.native_random("XE_DAY_MESSAGES_1") or "", "neutral")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_night_messages", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if services.random.native_probability(1, 6) and services.gameplay.environment.is_night() and is_can_see_outside(actor) then
            local w = core.weather_id()
            local snip = (w == "clear" or w == "sunny") and "XE_NIGHT_MESSAGES_CLEAR_1" or "XE_NIGHT_MESSAGES_CLOUDY_1"
            services.messages.add(services.snippets.native_random(snip) or "", "neutral")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:labyrinth_world.xe_scraggy_boo_messages", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_items(actor, "book_teens_deduction", 1, 0) then
            services.messages.add(services.snippets.native_random("XE_SCRAGGY-BOO_MESSAGES_1") or "", "neutral")
            return true
        end
        return false
    end,
})
