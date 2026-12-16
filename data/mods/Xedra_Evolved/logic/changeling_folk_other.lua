local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local weather_glamour = require("logic.shared.weather_glamour")
local services = ccb.services

local FREEZING_KELVIN = ((31 - 32) * 5 / 9) + 273.15

local BROWNIE_DOOR_TERRAINS = {
    t_door_white_frame = true, t_door_frame = true, t_door_lab_frame = true, t_door_red_frame = true,
    t_door_green_frame = true, t_door_gray_frame = true, t_mdoor_lab_frame = true, t_mdoor_frame = true,
    t_door_bar_o = true, t_door_o = true, t_door_lab_o = true, t_door_green_o = true, t_door_gray_o = true,
    t_door_red_o = true, t_door_white_o = true, t_door_glass_gray_o = true, t_door_glass_green_o = true,
    t_door_glass_red_o = true, t_door_glass_lab_o = true, t_door_glass_o = true, t_door_metal_lab_o = true,
    t_door_metal_o = true, t_door_glass_white_o = true, t_secretdoor_concrete_o = true,
    t_secretdoor_metal_o = true, t_screen_door_o = true, t_door_metal_bulkhead_o = true,
    t_door_glass_frosted_lab_o = true, t_door_glass_frosted_o = true, t_laminated_door_glass_o = true,
    t_rdoor_o = true, t_ballistic_door_glass_o = true, t_door_metal_corrugated_o = true,
    t_reinforced_door_glass_o = true, t_reinforced_door_glass_lab_o = true,
}

local FAEWILD_ENNUI_MORALE = {
    [15] = { -15, 25 }, [25] = { -25, -25 }, [50] = { -50, -50 }, [75] = { -75, -75 }, [100] = { -100, -100 },
}

local FAE_GRAMARYE_TRAITS = {
    "CHANGELING_MAGIC", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER",
    "UNDINE", "SYLPH", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT",
}
local FAE_GRAMARYE_SCHOOLS = {
    CHANGELING_MAGIC = true, CHANGELING_SEASONAL_MAGIC_SPRING = true,
    CHANGELING_SEASONAL_MAGIC_SUMMER = true, CHANGELING_SEASONAL_MAGIC_AUTUMN = true,
    CHANGELING_SEASONAL_MAGIC_WINTER = true, ARVORE = true, SALAMANDER = true,
}

local POOKA_ANIMAL_SPECIES = {
    "MAMMAL", "AMPHIBIAN", "BIRD", "REPTILE", "FISH",
    "KRAKEN", "INSECT", "CENTIPEDE", "INSECT_FLYING", "SPIDER",
}
local POOKA_FORMS = {
    { index = 1, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bat", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bat.can", trait = "POOKA_SHAPESHIFT_FULL_BAT", label = "Bat", description = "You will be able to assume the form of a bat.", hotkey = "1", show_disabled = true },
    { index = 2, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_raven", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_raven.can", trait = "POOKA_SHAPESHIFT_FULL_RAVEN", label = "Raven", description = "You will be able to assume the form of a raven.", hotkey = "2", show_disabled = true },
    { index = 3, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bear", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bear.can", trait = "POOKA_SHAPESHIFT_FULL_BEAR", label = "Bear", description = "You will be able to assume the form of a bear.", hotkey = "3", show_disabled = true },
    { index = 4, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_deer", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_deer.can", trait = "POOKA_SHAPESHIFT_FULL_DEER", label = "Deer", description = "You will be able to assume the form of a deer.", hotkey = "4", show_disabled = true },
    { index = 5, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_wolf", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_wolf.can", trait = "POOKA_SHAPESHIFT_FULL_WOLF", label = "Wolf", description = "You will be able to assume the form of a wolf.", hotkey = "5", show_disabled = true },
    { index = 6, action_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_cougar", query_id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_cougar.can", trait = "POOKA_SHAPESHIFT_FULL_COUGAR", label = "Cougar", description = "You will be able to assume the form of a cougar.", hotkey = "6", show_disabled = true },
}

local SELKIE_RAIN_WEATHERS = {
    magic_weather_light_drizzle = true, magic_weather_drizzle = true, magic_weather_rain = true,
    magic_weather_rainstorm = true, magic_weather_thunder = true, magic_weather_lightning = true,
    weather_light_drizzle = true, weather_drizzle = true, weather_rain = true,
    weather_rainstorm = true, weather_thunder = true, weather_lightning = true,
}
local SELKIE_NEAR_OM_LOCS = {
    "generic_river_bank", "generic_river", "river_center", "river",
    "river_c_not_ne", "river_c_not_nw", "river_c_not_se", "river_c_not_sw",
    "lake_shore", "lake_surface", "ocean", "ocean_shore", "ocean_surface",
    "ocean_bed", "ocean_water_cube", "pond_field",
}
local SELKIE_AT_OM_LOCS = {
    "fishing_pond_0_0", "fishing_pond_1_0", "fishing_pond_0_1", "fishing_pond_1_1", "forest_water",
    "undine_genius_loci_NW", "undine_genius_loci_NE", "undine_genius_loci_SW", "undine_genius_loci_SE",
}
local TROW_MINING_ACTIVITIES = { ACT_MULTIPLE_MINE = true, ACT_PICKAXE = true }

local function creature_outside(creature)
    local snap = core.creature_snap(creature)
    return snap ~= nil and snap.outside == true
end

local function is_alive_character(creature)
    return creature ~= nil and services.characters.is_alive(creature).value == true
end

local function actor_thirst(actor)
    local snap = core.char_snap(actor)
    return (snap and snap.needs and snap.needs.thirst) or 0
end

local function is_trow_mining_event(actor, p)
    return core.has_trait_bool(actor, "TROW_WHILE_MINING_NO_EATING_OR_SLEEP")
        and p ~= nil and TROW_MINING_ACTIVITIES[p.activity or ""] == true
end

local function is_fae_gramarye_event(actor, p)
    return core.has_any_trait(actor, FAE_GRAMARYE_TRAITS)
        and p ~= nil and FAE_GRAMARYE_SCHOOLS[p.school or ""] == true
end

local function apply_faewild_addiction_snippet(actor)
    if not core.has_effect(actor, "sleep") then
        services.messages.add(services.snippets.native_random("faewild_addiction") or "", "warning")
        return true
    end
    services.messages.add(services.snippets.native_random("faewild_addiction_dream") or "", "warning")
    return false
end

local function apply_faewild_ennui(actor)
    local entry = FAEWILD_ENNUI_MORALE[core.char_val_extra(actor, "morale")]
    if entry then
        local gid = core.safe_id("morale", "morale_craving_faewild")
        if actor and gid then
            services.morale.add(actor, gid, entry[1], entry[2], {
                duration = services.time.duration(1, "hour"),
                decay_start = services.time.duration(30, "minute"),
            })
        end
    end
    core.add_effect(actor, "faewild", 5400)
end

local function run_faewild_addiction(actor)
    if services.random.native_int(0, 800) <= formulas.addiction_rational(800, 20, core.addiction(actor, "faewild", "intensity")) then
        apply_faewild_addiction_snippet(actor)
        apply_faewild_ennui(actor)
        return true
    end
    return false
end

local function run_dreams_gracken_and_fae(actor)
    if core.has_trait_bool(actor, "GRACKEN") then
        services.messages.add(services.snippets.native_random("gracken_wake_up") or "", "neutral")
        return true
    end
    if core.var_num(actor, "changeling_advancement_dreams_counter") >= 1 and core.has_trait_bool(actor, "VAMPIRE") then
        services.messages.add(services.snippets.native_random("vampire_infected_fae_wake_up") or "", "bad")
    else
        services.messages.add(services.snippets.native_random("fae_wake_up") or "", "neutral")
    end
    return false
end

local function run_boann_non_player_real(actor)
    if not is_alive_character(actor) then
        return false
    end
    core.cast_spell(actor, "boann_banish_monsters_check", false, nil)
    core.cast_spell(actor, "boann_heal", false, nil)
    core.add_effect(actor, "effect_goblin_fruit_nobleed", 2)
    core.add_effect(actor, "panacea", 2)
    core.add_effect(actor, "cureall", 2)
    core.msg("Boann waves her hands as her opponent strikes her, and they vanish in a swirl of multicolored lights.", "neutral", actor)
    return true
end

local function run_call_daffodil(actor)
    if core.has_effect(actor, "called_daffodil") then
        core.msg("You can't call more daffodil yet.", "bad", actor)
        return true
    end
    core.add_effect(actor, "called_daffodil", 86400)
    core.cast_spell(actor, "call_daffodil_real", false, nil)
    return false
end

local function is_selkie_goblin_fruit_eligible(actor)
    if creature_outside(actor) and SELKIE_RAIN_WEATHERS[core.weather_id() or ""] == true then
        return true
    end
    for _, loc in ipairs(SELKIE_NEAR_OM_LOCS) do
        if core.near_om_loc(actor, loc, 1) then
            return true
        end
    end
    for _, loc in ipairs(SELKIE_AT_OM_LOCS) do
        if core.at_om_location(actor, loc) then
            return true
        end
    end
    return false
end

local function spawn_mon_pop_near(actor, mon_id, count, min_r, max_r)
    local origin = core.creature_pos(actor)
    local gid = core.safe_id("monster", mon_id) or core.safe_id("monster_group", mon_id)
    if origin and gid then
        services.spawns.population(gid, origin, { count = math.floor(count), min_radius = min_r, max_radius = max_r })
    end
end

local function run_brownie_home_teleport(actor)
    if not ((not creature_outside(actor)) and BROWNIE_DOOR_TERRAINS[core.char_terrain_id(actor) or ""] == true) then
        core.msg("You must be in a doorway to hurry home.", "bad", actor)
        return false
    end
    core.set_global("brownie_home_teleport", 0)
    local pos = core.creature_pos(actor)
    if pos then
        local mr = services.monsters.nearby(pos, 45, nil)
        for _, m in ipairs((mr.ok and mr.value) or {}) do
            hooks.call("xedra:changeling_folk.brownie_home_teleport_sight_check_monster", { actor = m, target = actor })
        end
    end
    local npcs = services.npcs.loaded()
    for _, n in ipairs((npcs and npcs.ok and npcs.value) or {}) do
        hooks.call("xedra:changeling_folk.brownie_home_teleport_sight_check_npc", { actor = n.handle or n, target = actor })
    end
    if core.global_num("brownie_home_teleport") == 0 then
        core.teleport_actor(actor, core.var_tripoint(actor, "brownie_home_teleport_loc"))
        core.msg("You slip through the door and head straight home.", "good", actor)
    else
        core.msg("You must be unobserved to hurry home!", "bad", actor)
    end
    return true
end

local function run_xe_brownie_faction_base(actor)
    if (not core.is_avatar(actor)) or core.has_trait_bool(actor, "FAE_ENMITY") then
        return core.deact_char(actor, "eoc_deact:EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE")
    end
    if core.at_om_location(actor, "FACTION_CAMP_ANY")
        and not core.has_effect(actor, "sleep")
        and core.var_str(actor, "xe_brownie_in_faction_event_has_run", "") ~= "yes"
        and services.random.native_probability(1, 25) then
        local loc = core.find_location(actor, nil, nil, nil, { min_radius = 5, max_radius = 10, passable_only = true })
        hooks.call("xedra:changeling_folk.xe_brownie_in_your_faction_base_success", { actor = actor, brownie_spawn_location = loc })
        return true
    end
    return false
end

local function run_selkie_dense_fog(actor)
    if core.global_num("magic_weather_dense_fog") ~= 1 then
        core.msg("A thick fog begins to rise.", "neutral", actor)
        core.set_global("magic_weather_dense_fog", 1)
        core.add_effect(actor, "effect_controlling_weather_fog", 21600)
        core.schedule(core.rand_int(15, 45), "xedra:paraclesians.call_next_weather", { actor = actor })
        local traits = core.sum_traits_cat(actor, "FAIR_FOLK_COMMONER_SELKIE", "ALL")
        local sk = core.skill(actor, "gramarye")
        local mastery = formulas.selkie_has_weather_mastery(actor)
        local lo = ((traits * 9.8) + (sk * 34.53) + 203.1) * mastery
        local hi = ((traits * 24.15) + (sk * 102.75) + 747.75) * mastery
        core.schedule(core.rand_int(lo, hi), "xedra:changeling_folk.selkie_change_weather_dense_fog_remove", { actor = actor })
        return true
    end
    weather_glamour.clear_dense_fog_weather(actor, "You release your command over the fog and it begins to disperse.", true)
    return false
end

local function run_selkie_lightningstorm(actor)
    local w = core.weather_id()
    if w == "magic_weather_rainstorm" or w == "rainstorm" then
        core.set_var(actor, "weather_change_limit", 6)
        core.set_global("magic_weather_rainstorm", 0)
        core.set_global("magic_weather_lightning", 1)
        core.add_effect(actor, "effect_controlling_weather_lightningstorm", 21600)
        core.add_effect(actor, "effect_controlling_weather", 1800)
        hooks.call("xedra:paraclesians.call_next_weather", { actor = actor })
        core.msg("The sky explodes in a frenzy of lightning!", "mixed", actor)
        core.schedule(core.rand_int(600, 1800), "xedra:changeling_folk.selkie_change_weather_lightningstorm_end", { actor = actor })
        return true
    end
    core.msg("You need a heavy rainstorm to agitate it into lightning.", "bad", actor)
    return false
end

local function run_selkie_fog_cloak(actor)
    if not core.has_effect(actor, "effect_selkie_fog_cloak") then
        local traits = core.sum_traits_cat(actor, "FAIR_FOLK_COMMONER_SELKIE", "ALL")
        local sk = core.skill(actor, "gramarye")
        local dur = services.random.native_float((traits * 5.6) + (sk * 51.2) + 135.4, (traits * 13.8) + (sk * 123.05) + 498.5)
        core.add_effect(actor, "effect_selkie_fog_cloak", dur)
        return true
    end
    core.remove_effect(actor, "effect_selkie_fog_cloak")
    return false
end

local function run_hydrating_gout_low(actor)
    local thirst = actor_thirst(actor)
    if thirst <= 0 and services.random.native_probability(1, math.max(1, 35 + thirst)) then
        core.add_effect(actor, "shakes", 60)
        return true
    end
    return false
end

local function run_hydrating_gout_medium(actor)
    local thirst = actor_thirst(actor)
    if thirst < -20 and services.random.native_probability(1, math.max(1, 50 + thirst)) then
        if actor then
            services.characters.adjust(actor, { pain = 1 })
        end
        return true
    end
    return false
end

local function run_hydrating_gout_high(actor)
    local thirst = actor_thirst(actor)
    if thirst < -60 and services.random.native_probability(1, math.max(1, 110 + thirst)) then
        core.add_effect(actor, "stunned", 1)
        return true
    end
    return false
end

local function run_hydrating_gout_lethal(actor)
    if actor_thirst(actor) <= -100 then
        core.set_char_hp(actor, "torso", 1, "-=")
        return true
    end
    return false
end

local function run_hydrating_gout_symptoms(actor)
    core.set_char_val_extra(actor, "thirst", 1, "-=")
    run_hydrating_gout_low(actor)
    run_hydrating_gout_medium(actor)
    run_hydrating_gout_high(actor)
    run_hydrating_gout_lethal(actor)
end

-- Table-driven { actor = "creature?" } actions without `when`
for _, spec in ipairs({
    { id = "xedra:changeling_folk.attempt_horse_familiar_fail_message", fn = function(a) core.msg("You lack the excess blood needed, you must be engorged or even tick-like before you can attempt this.", "bad", a); return true end },
    { id = "xedra:changeling_folk.feed_horse_familiar_fail_message", fn = function(a) core.msg("You lack the excess blood needed.", "bad", a); return true end },
    { id = "xedra:changeling_folk.call_daffodil", fn = run_call_daffodil },
    { id = "xedra:changeling_folk.brownie_home_teleport_actual_teleport", fn = run_brownie_home_teleport },
    { id = "xedra:changeling_folk.xe_brownie_in_your_faction_base", fn = run_xe_brownie_faction_base },
    { id = "xedra:changeling_folk.dreams_or_nightmares_gracken_and_fae", fn = run_dreams_gracken_and_fae },
    { id = "xedra:changeling_folk.faewild_addiction_snippet_type", fn = apply_faewild_addiction_snippet },
    { id = "xedra:changeling_folk.faewild_ennui", fn = function(a) apply_faewild_ennui(a); return true end },
    { id = "xedra:changeling_folk.faewild_addiction", fn = run_faewild_addiction },
    { id = "xedra:changeling_folk.selkie_change_weather_dense_fog", fn = run_selkie_dense_fog },
    { id = "xedra:changeling_folk.selkie_change_weather_lightningstorm", fn = run_selkie_lightningstorm },
    { id = "xedra:changeling_folk.selkie_fog_cloak", fn = run_selkie_fog_cloak },
    { id = "xedra:changeling_folk.hydrating_gout_symptoms_low", fn = run_hydrating_gout_low },
    { id = "xedra:changeling_folk.hydrating_gout_symptoms_medium", fn = run_hydrating_gout_medium },
    { id = "xedra:changeling_folk.hydrating_gout_symptoms_high", fn = run_hydrating_gout_high },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return spec.fn(core.resolve_actor(p))
        end,
    })
end

-- Table-driven { actor = "creature?" } actions with `when`
for _, spec in ipairs({
    {
        id = "xedra:changeling_folk.checking_the_black_horse",
        when_fn = function(a) return not core.has_effect(a, "effect_fed_the_black_horse") and core.has_trait_bool(a, "DHAMPIR_BLACKEN_SOUL_ARION") end,
        run_fn = function(a)
            core.notice("You didn't feed your horse and now the world with pay the price.  And maybe you will as well.", a)
            core.cast_spell(a, "dhampir_horse_blood_hungry_polymorph_spell", false, nil)
        end,
    },
    {
        id = "xedra:changeling_folk.feeding_the_black_horse",
        when_fn = function(a) return core.mons_nearby(a, { "mon_beneficial_polymorph_arion" }, 1000) > 0 and core.has_trait_bool(a, "DHAMPIR_BLACKEN_SOUL_ARION") end,
        run_fn = function(a)
            core.notice("It's time to feed the beast that was your horse before it goes feral with hunger.", a)
            core.add_effect(a, "effect_feed_the_black_horse", 259200)
            core.schedule(345600, "xedra:changeling_folk.checking_the_black_horse", { actor = a })
        end,
    },
    {
        id = "xedra:changeling_folk.boann_retaliation_non_player_targeting",
        when_fn = function(a) return core.has_effect(a, "boann_retaliation_mark") end,
        run_fn = function(a) core.cast_spell(a, "boann_banish_monsters", false, nil) end,
    },
    {
        id = "xedra:changeling_folk.selkie_change_weather_dense_fog_remove",
        when_fn = function() return core.global_num("magic_weather_dense_fog") == 1 end,
        run_fn = function(a)
            core.msg("The thick fog begins to disperse.", "neutral", a)
            weather_glamour.clear_dense_fog_weather(a, nil, false)
        end,
    },
    {
        id = "xedra:changeling_folk.selkie_change_weather_lightningstorm_end",
        when_fn = function() return core.global_num("magic_weather_lightning") == 1 end,
        run_fn = function(a)
            core.set_var(a, "weather_change_limit", 0)
            core.remove_effect(a, "effect_controlling_weather")
            core.remove_effect(a, "effect_controlling_weather_lightningstorm")
        end,
    },
    {
        id = "xedra:changeling_folk.trow_while_mining",
        deact_key = "eoc_deact:EOC_TROW_WHILE_MINING",
        deact_fn = function(a) return not core.has_trait_bool(a, "TROW_WHILE_MINING_NO_EATING_OR_SLEEP") end,
        when_fn = function(a) return core.has_effect(a, "effect_trow_no_eating_or_sleep") end,
        run_fn = function(a) core.adjust_calories(a, core.var_num(a, "calories_pre_mining"), "=", true) end,
    },
    {
        id = "xedra:changeling_folk.hydrating_gout_symptoms_lethal",
        when_fn = function(a) return actor_thirst(a) <= -100 end,
        run_fn = function(a) core.set_char_hp(a, "torso", 1, "-=") end,
    },
    {
        id = "xedra:changeling_folk.hydrating_gout_symptoms_start",
        when_fn = function(a) return core.has_effect(a, "xe_hydrating_gout_incubation") end,
        run_fn = function(a)
            core.add_effect(a, "xe_hydrating_gout", 8400 + services.random.native_int(0, 8400))
            core.remove_effect(a, "xe_hydrating_gout_incubation")
        end,
    },
    {
        id = "xedra:changeling_folk.hydrating_gout_symptoms",
        when_fn = function(a) return core.has_effect(a, "xe_hydrating_gout") end,
        run_fn = run_hydrating_gout_symptoms,
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = (not spec.deact_key) and function(p) return spec.when_fn(core.resolve_actor(p)) end or nil,
        run = function(p)
            local actor = core.resolve_actor(p)
            if spec.deact_key and spec.deact_fn(actor) then return core.deact_char(actor, spec.deact_key) end
            if not spec.when_fn(actor) then
                return false
            end
            spec.run_fn(actor)
            return true
        end,
    })
end

-- Horse familiar feeding & bonding
for _, spec in ipairs({
    { id = "xedra:changeling_folk.attempt_horse_familiar", min_blood = 2400, cost = 2000, ok_msg = "You feed your blood and will into this once docile horse, transforming it into a familiar worthy of a hunter of monsters and men.", fail_hook = "xedra:changeling_folk.attempt_horse_familiar_fail_message" },
    { id = "xedra:changeling_folk.feed_horse_familiar", min_blood = 1800, cost = 1000, ok_msg = "You feed your blood to this monstrous nightmare horse and it swallows the blood like an addict with their vice of choice after a forced avoidance.", fail_hook = "xedra:changeling_folk.feed_horse_familiar_fail_message" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.vitamin(actor, "human_blood_vitamin") >= spec.min_blood then
                core.cast_spell(actor, "dhampir_horse_familiar_spell", false, nil)
                core.adjust_vitamin(actor, "human_blood_vitamin", spec.cost, "-=")
                core.msg(spec.ok_msg, "info", actor)
                return true
            end
            hooks.call(spec.fail_hook, { actor = actor })
            return false
        end,
    })
end

-- Boann retaliation
hooks.define({
    id = "xedra:changeling_folk.boann_retaliation_non_player_real",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p) return is_alive_character(core.resolve_actor(p)) end,
    run = function(p) return run_boann_non_player_real(core.resolve_actor(p)) end,
})

hooks.define({
    id = "xedra:changeling_folk.boann_retaliation_non_player",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p) run_boann_non_player_real(core.resolve_actor(p)); return true end,
})

hooks.define({
    id = "xedra:changeling_folk.boann_retaliation_real",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p) return is_alive_character(core.resolve_actor(p)) and core.is_avatar(core.resolve_target(p)) end,
    run = function(p)
        local actor = core.resolve_actor(p)
        local victim = core.resolve_target(p)
        if not (is_alive_character(actor) and core.is_avatar(victim)) then
            return false
        end
        local dest = core.find_location(victim, { terrain = "forest", match = "CONTAINS" }, { z = 0, search_range = 1200, min_distance = 250, random = true })
        core.notice("Boann waves her hands as you strike her, and you are enveloped by a swirl of multicolored lights.", victim)
        core.cast_spell(actor, "boann_heal", false, nil)
        core.remove_effect(actor, "hit_by_player")
        core.add_effect(actor, "effect_goblin_fruit_nobleed", 2)
        core.add_effect(actor, "panacea", 2)
        core.add_effect(actor, "cureall", 2)
        spawn_mon_pop_near(actor, "mon_wild_huntsman", 4 + services.random.native_int(0, 2), 2, 7)
        spawn_mon_pop_near(actor, "mon_wild_hunt_hound", 8 + services.random.native_int(0, 4), 4, 10)
        if dest then
            core.teleport_actor(victim, dest, { force = true })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.boann_retaliation",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local victim = core.resolve_target(p) or services.characters.avatar()
        if core.has_effect(actor, "hit_by_player") then
            hooks.call("xedra:changeling_folk.boann_retaliation_real", { actor = actor, target = victim })
            return true
        end
        hooks.call("xedra:changeling_folk.boann_retaliation_non_player", { actor = actor, target = victim })
        return false
    end,
})

-- Goblin fruit generators (Brownie, Pooka, Selkie, Trow)
for _, spec in ipairs({
    { id = "xedra:changeling_folk.brownie_goblin_fruit", group = "spell_spawned_goblin_fruit_brownie", fail_msg = "You must be inside and unobserved to call forth a goblin fruit.", eligible = function(a) return (not creature_outside(a)) and core.mons_nearby(a, {}, 8) == 0 and core.chars_nearby(a, 8, "any") == 0 end },
    { id = "xedra:changeling_folk.pooka_goblin_fruit", group = "spell_spawned_goblin_fruit_pooka", fail_msg = "You must be near an animal to call forth a goblin fruit.", eligible = function(a) return core.species_nearby(a, POOKA_ANIMAL_SPECIES, 30) >= 1 end },
    { id = "xedra:changeling_folk.selkie_goblin_fruit", group = "spell_spawned_goblin_fruit_selkie", fail_msg = "You must be near water or under the rain to call forth a goblin fruit.", eligible = is_selkie_goblin_fruit_eligible },
    { id = "xedra:changeling_folk.trow_goblin_fruit", group = "spell_spawned_goblin_fruit_trow", fail_msg = "You must be under the ground or at night to call forth a goblin fruit.", eligible = function(a) return services.gameplay.environment.is_night() or core.creature_z(a) <= -1 end },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if spec.eligible(actor) then
                core.spawn_item(actor, spec.group, 1, true, false)
                return true
            end
            core.msg(spec.fail_msg, "bad", actor)
            return false
        end,
    })
end

-- Brownie teleport & faction event helpers
for _, hid in ipairs({
    "xedra:changeling_folk.brownie_home_teleport_sight_check_monster",
    "xedra:changeling_folk.brownie_home_teleport_sight_check_npc",
}) do
    hooks.define({
        id = hid,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function() core.set_global("brownie_home_teleport", 1); return true end,
    })
end

hooks.define({
    id = "xedra:changeling_folk.brownie_indoor_blink_success",
    kind = "action",
    params = { actor = "creature?", brownie_teleport = "tripoint?", attempt = "integer?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local loc = p and p.brownie_teleport or nil
        if loc and not core.pos_is_outside(loc) then
            core.teleport_actor(actor, loc)
            core.msg("You carefully slip through the cracks.", "good", actor)
            return true
        end
        local attempt = (p and p.attempt) or 0
        if loc and attempt < 16 then
            hooks.call("xedra:changeling_folk.brownie_indoor_blink", { actor = actor, attempt = attempt + 1 })
        end
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.brownie_indoor_blink",
    kind = "action",
    params = { actor = "creature?", attempt = "integer?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not creature_outside(actor) then
            local loc = core.find_location(actor, nil, nil, nil, { min_radius = 5, max_radius = 10, passable_only = true })
            hooks.call("xedra:changeling_folk.brownie_indoor_blink_success", { actor = actor, brownie_teleport = loc, attempt = (p and p.attempt) or 0 })
            return true
        end
        core.msg("You must be indoors to slip through the cracks.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.xe_brownie_in_your_faction_base_success",
    kind = "action",
    params = { actor = "creature?", brownie_spawn_location = "tripoint?" },
    when = function(p) local loc = p and p.brownie_spawn_location or nil; return loc ~= nil and not core.pos_is_outside(loc) end,
    run = function(p)
        local loc = p and p.brownie_spawn_location or nil
        if not (loc and not core.pos_is_outside(loc)) then
            return false
        end
        local actor = core.resolve_actor(p)
        local origin = core.creature_pos(actor)
        local gid = core.safe_id("monster", "mon_xe_strange_event_brownie") or core.safe_id("monster_group", "mon_xe_strange_event_brownie")
        if origin and gid then
            local sr = services.spawns.population(gid, origin, { count = 1, indoor_only = true, lifespan = services.time.duration_from_turns(150) })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                core.msg("A wizened, hairy creature suddenly appears out of thin air!", "warning", actor)
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.xe_strange_event_brownie_conversation",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local npc = core.resolve_target(p)
        if core.has_any_trait(actor, { "UNKNOWING_CHANGELING_NOBLE", "UNKNOWING_CHANGELING_COMMONER_BROWNIE" }) then
            if npc then services.npcs.open_dialogue(npc, actor) end
            return true
        end
        core.msg("The strange creature sees you and starts before spinning around and vanishing into thin air.", "mixed", actor)
        core.grant_trait(actor, "XE_FACTION_CAMP_BROWNIE_BLESSING")
        if npc then
            local cs = core.creature_snap(npc)
            local fn = (cs and cs.kind == "monster") and services.monsters.die or services.characters.die
            fn(npc, { remove_corpse = true, suppress_message = true })
        end
        return false
    end,
})

-- Gramarye XP & Pooka forms
hooks.define({
    id = "xedra:changeling_folk.fae_gramarye_skill_exp",
    kind = "action",
    params = { actor = "creature?", school = "string?", difficulty = "number?" },
    when = function(p) return is_fae_gramarye_event(core.resolve_actor(p), p) end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not is_fae_gramarye_event(actor, p) then
            return false
        end
        local skill_gid = core.safe_id("skill", "gramarye")
        if actor and skill_gid then
            local speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
            local next_exp = math.floor(core.skill_exp(actor, "gramarye", true) + (250 * (p.difficulty or 0) * speed))
            services.skills.set(actor, skill_gid, { exercise_raw = next_exp })
        end
        return true
    end,
})

for _, spec in ipairs(POOKA_FORMS) do
    hooks.define({
        id = spec.query_id,
        kind = "query",
        params = { actor = "creature?" },
        run = function() return true end,
    })
    hooks.define({
        id = spec.action_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p) core.grant_trait(core.resolve_actor(p), spec.trait); return true end,
    })
end

hooks.define({
    id = "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait",
    kind = "action",
    params = { actor = "creature?", trait = "string?" },
    when = function(p) return p ~= nil and p.trait == "POOKA_SHAPESHIFT_FULL_SELECTOR" end,
    run = function(p)
        if not (p and p.trait == "POOKA_SHAPESHIFT_FULL_SELECTOR") then
            return false
        end
        core.run_choice_menu("What form will you be able to assume?", POOKA_FORMS, core.resolve_actor(p), core.resolve_target(p), nil, { allow_cancel = false })
        return true
    end,
})

-- Selkie rains & rainstorm triggers/initiators
for _, spec in ipairs({
    { id = "xedra:changeling_folk.selkie_change_weather_rains", not_winter_hook = "xedra:changeling_courts.selkie_change_weather_rains_not_winter" },
    { id = "xedra:changeling_folk.selkie_change_weather_rainstorm", not_winter_hook = "xedra:changeling_courts.selkie_change_weather_rainstorm_not_winter" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.weather_val("temperature") > FREEZING_KELVIN then
                hooks.call(spec.not_winter_hook, { actor = actor })
                return true
            end
            core.msg("The weather is too cold for you to control it.", "bad", actor)
            return false
        end,
    })
end

for _, spec in ipairs({
    { id = "xedra:changeling_folk.selkie_change_weather_rains_initiate", limit = 3, weather_effect = "effect_controlling_weather_rains" },
    { id = "xedra:changeling_folk.selkie_change_weather_rainstorm_initiate", limit = 4, weather_effect = "effect_controlling_weather_rainstorm" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p) return not core.has_effect(core.resolve_actor(p), "effect_controlling_weather_lightningstorm") end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_effect(actor, "effect_controlling_weather_lightningstorm") then
                return false
            end
            local traits = core.sum_traits_cat(actor, "FAIR_FOLK_COMMONER_SELKIE", "ALL")
            local sk = core.skill(actor, "gramarye")
            local mastery = formulas.selkie_has_weather_mastery(actor)
            weather_glamour.begin_weather_stage_control(actor, {
                limit = spec.limit,
                stage_lo = 60,
                stage_hi = 180,
                weather_effect = spec.weather_effect,
                dur_lo = ((traits * 17.15) + (sk * 60.43) + 355.43) * mastery,
                dur_hi = (traits * 42.26) + (((sk * 179.81) + 1233.79) * mastery),
            })
            return true
        end,
    })
end

-- Trow mining, Hydrating Gout incubation, Faeblood hallucinations
for _, spec in ipairs({
    {
        id = "xedra:changeling_folk.trow_start_mining",
        fn = function(a)
            local snap = core.char_snap(a)
            core.set_var(a, "calories_pre_mining", (snap and snap.needs and snap.needs.stored_kcal) or 0)
            core.add_effect(a, "effect_trow_no_eating_or_sleep", -1)
        end,
    },
    { id = "xedra:changeling_folk.trow_end_mining", fn = function(a) core.remove_effect(a, "effect_trow_no_eating_or_sleep") end },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", activity = "string?" },
        when = function(p) return is_trow_mining_event(core.resolve_actor(p), p) end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not is_trow_mining_event(actor, p) then
                return false
            end
            spec.fn(actor)
            return true
        end,
    })
end

hooks.define({
    id = "xedra:changeling_folk.hydrating_gout_symptoms_incubation",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p) return p ~= nil and p.effect == "xe_hydrating_gout_incubation" end,
    run = function(p)
        if not (p and p.effect == "xe_hydrating_gout_incubation") then
            return false
        end
        core.schedule(core.rand_int(3600, 7200), "xedra:changeling_folk.hydrating_gout_symptoms_start", { actor = core.resolve_actor(p) })
        return true
    end,
})

for _, spec in ipairs({
    { id = "xedra:changeling_folk.faeblood_hallu_light", intensity = 3, visuals = false },
    { id = "xedra:changeling_folk.faeblood_hallu_hard", intensity = 4, visuals = true },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p) return core.has_effect(core.resolve_actor(p), "drank_fae_blood_hallucination", nil, spec.intensity) end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not core.has_effect(actor, "drank_fae_blood_hallucination", nil, spec.intensity) then
                return false
            end
            core.add_effect(actor, "hallu", 1800, nil, 1)
            if spec.visuals then
                core.add_effect(actor, "visuals", 1800, nil, 1)
            end
            return true
        end,
    })
end
