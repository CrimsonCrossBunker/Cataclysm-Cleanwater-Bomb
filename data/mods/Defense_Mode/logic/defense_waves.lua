local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local FORTRESS_TRAP_TERRAINS = {
    "field",
    "forest",
    "forest_thick",
    "lake_shore",
    "lake_surface",
}

local PREVENT_DEATH_CLEAR_EFFECTS = {
    "hypovolemia",
    "redcells_anemia",
    "grabbed",
    "staggered",
    "bite",
    "bleed",
}

local REVIVE_BODY_PARTS = {
    "torso",
    "head",
    "arm_l",
    "arm_r",
    "leg_l",
    "leg_r",
}

local RANDOM_EVENT_POOL = {
    { hook = "defense_mode:defense_waves.random_npc",        weight = 10 },
    { hook = "defense_mode:defense_waves.random_npc_robber", weight = 6 },
    { hook = "defense_mode:defense_waves.bandit_attack",     weight = 1 },
}

local WAVE_FACTIONS = {
    {
        hook = "defense_mode:defense_waves.wave_spawn_zombies",
        flag = "regular_zombies_allowed",
        groups = { { "GROUP_VANILLA_ONLY_HUMANS", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_special_zombies",
        flag = "special_zombies_allowed",
        groups = { { "GROUP_ZOMBIE", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_spiders",
        flag = "spiders_allowed",
        groups = { { "GROUP_SPIDER_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_robots",
        flag = "robots_allowed",
        groups = { { "GROUP_ROBOT_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_triffids",
        flag = "triffids_allowed",
        groups = { { "GROUP_TRIFFID_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_subspace",
        flag = "subspace_allowed",
        groups = { { "GROUP_NETHER_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_dinos",
        flag = "dinos_allowed",
        groups = { { "GROUP_DINOSAUR_DANGEROUS", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_lizardfolk",
        flag = "lizardfolk_allowed",
        groups = { { "GROUP_LIZARDFOLK_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_golems",
        flag = "golems_allowed",
        groups = { { "GROUP_GOLEM_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_goblins",
        flag = "goblins_allowed",
        groups = { { "GROUP_GOBLIN_STANDARD", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_orcs",
        flag = "orcs_allowed",
        groups = { { "GROUP_ORC_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_megafauna",
        flag = "megafauna_allowed",
        groups = { { "GROUP_MEGAFAUNA_DM", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_psychics",
        flag = "mindovermatter_allowed",
        groups = { { "GROUP_FERAL_PSYCHIC_DM", 1 }, { "GROUP_VANILLA_ONLY_HUMANS", 2 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_candy",
        flag = "candymonsters_allowed",
        groups = { { "GROUP_SWEET_HORDE", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_mythos",
        flag = "mythos_allowed",
        groups = { { "GROUP_MYTHOS_SPAWN", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_exodii",
        flag = "exodii_allowed",
        groups = { { "GROUP_DEFENSE_MODE_EXODII", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_xedra",
        flag = "xedra_allowed",
        groups = { { "GROUP_DEFENSE_MODE_XEDRA", 3 } },
    },
    {
        hook = "defense_mode:defense_waves.wave_spawn_aftershock",
        flag = "aftershock_allowed",
        groups = { { "AFS_GROUP_DM", 3 } },
    },
}

local SPECIAL_WAVES = {
    {
        hook = "defense_mode:defense_waves.wave_special_ferals",
        wave = 5,
        group = "GROUP_FERAL",
        notice = "You hear the wild howls of crazed individuals and unintelligible, carnal gibberish and slavering cries.  Something is coming, and it doesn't have your best interest in mind.",
    },
    {
        hook = "defense_mode:defense_waves.wave_special_ratkin",
        wave = 15,
        group = "GROUP_RATKIN_EVOLVED",
        notice = "Squeaking and chittering can be heard nearby, with the pattering of many feet, like a swarm of rats traveling quickly.  However, this sounds more, organized?  Almost like they're all walking in formation.",
    },
    {
        hook = "defense_mode:defense_waves.wave_special_military",
        wave = 30,
        group = "GROUP_MIL_HELIPAD",
        notice = "You hear crazed, half-pronounced orders screamed from afar.  The tamping of boots and off-beat shouts of two-three-four sound like the signs of an approaching army, but all the footfall is out of tune.",
    },
}

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if ok then
        return gid
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or services.characters.avatar()
end

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function actor_num(actor, key)
    if not actor then
        return 0
    end
    local r = services.variables.get_number(actor, key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function actor_str(actor, key)
    if not actor then
        return ""
    end
    local r = services.variables.get_string(actor, key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return ""
end

local function actor_position(actor)
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    return r.ok and r.value and r.value.creature and r.value.creature.position or nil
end

local function rand_int(lo, hi)
    return services.random.native_int(math.floor(lo), math.floor(hi))
end

local function wave_spawn_number()
    return math.max(1, global_num("wave_number") * global_num("diffulty_modifier"))
end

local function spawn_group(actor, group_id, mult)
    local pos = actor_position(actor)
    local mg = safe_id("monster_group", group_id)
    if not pos or not mg then
        return
    end
    services.spawns.population(mg, pos, {
        count = math.floor(wave_spawn_number() * mult),
        min_radius = 20,
        max_radius = 40,
        outdoor_only = true,
    })
end

local function spawn_npc(actor, template_id, opts)
    local pos = actor_position(actor)
    local tpl = safe_id("npc_template", template_id)
    if pos and tpl then
        services.spawns.npc(tpl, pos, opts)
    end
end

local function pick_weighted(actor, pool)
    if #pool == 0 then
        return false
    end
    local weights = {}
    for i, entry in ipairs(pool) do
        weights[i] = math.max(0, entry.weight or 1)
    end
    local idx = services.random.weighted_index(weights)
    if idx and pool[idx] then
        return hooks.call(pool[idx].hook, { actor = actor })
    end
    return false
end

local function is_trapped_in_wilderness(actor)
    local pos = actor_position(actor)
    if not pos then
        return false
    end
    local omt = pos:project_to("omt")
    for _, ter_id in ipairs(FORTRESS_TRAP_TERRAINS) do
        if services.overmap.matches_location_near(omt, ter_id, 0) then
            return true
        end
    end
    return false
end

local function teleport_to_spawnpoint(actor)
    if not actor then
        return
    end
    local r = services.variables.get_global_tripoint("your_spawnpoint")
    if r.ok and r.value and r.value.exists and r.value.value then
        services.relocation.teleport_character(actor, r.value.value)
    end
end

local function caravan_area_clear(actor)
    local pos = actor_position(actor)
    if not pos then
        return false
    end
    local radius = (actor_num(actor, "search_radius") == 3) and 1 or 0
    local r = services.monsters.count_nearby(pos, nil, { radius = radius, attitude = "both" })
    return ((r.ok and r.value) or 0) <= 0
end

local function expand_for_actor(text, actor)
    local tr = services.translate(text)
    local r = services.text.expand_for(tr, actor, nil, nil, nil, actor == nil)
    if r.ok and type(r.value) == "string" then
        return r.value
    end
    return tr
end

hooks.define({
    id = "defense_mode:defense_waves.fortress_trap",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return is_trapped_in_wilderness(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not is_trapped_in_wilderness(actor) then
            return false
        end
        services.messages.add(services.translate("You can't leave your fortress behind!"), "bad")
        teleport_to_spawnpoint(actor)
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.random_event",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        local weather = services.weather.current()
        local weather_id = weather and weather.weather and weather.weather.value or nil
        if global_num("random_events_allowed") ~= 0 or weather_id == "portal_storm" then
            return false
        end
        -- Probability roll stays inside action run so query callers never draw RNG.
        if not services.random.native_probability(7, 10) then
            return false
        end
        pick_weighted(actor, RANDOM_EVENT_POOL)
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.random_npc",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        spawn_npc(resolve_actor(p), "random_survivor", { min_radius = 15, max_radius = 40, outdoor_only = true })
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.random_npc_robber",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        spawn_npc(resolve_actor(p), "random_survivor_nefarious", { min_radius = 15, max_radius = 40, outdoor_only = true })
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.bandit_attack",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        for _ = 1, 5 do
            spawn_npc(actor, "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true })
        end
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.troubleseek_off",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        services.variables.set_global("diffulty_modifier", global_num("diffulty_modifier") - 0.25)
        services.messages.add(services.translate("You stop seeking trouble for now."), "neutral")
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.troubleseek_on",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        services.variables.set_global("diffulty_modifier", global_num("diffulty_modifier") + 0.25)
        services.messages.add(services.translate("You start seeking trouble."), "neutral")
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.caravan_spawn",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return caravan_area_clear(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not caravan_area_clear(actor) then
            return false
        end
        spawn_npc(actor, "defense_mode_merchant", { min_radius = 2, max_radius = 3 })
        services.messages.add(services.translate("A caravan approaches!"), "good")
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.hire_merc_true",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        spawn_npc(resolve_actor(p), "follower_mercenary", { min_radius = 2, max_radius = 3 })
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.money_add_npc",
    kind = "action",
    params = { actor = "character?", npc = "character?" },
    when = function(p)
        return p.npc ~= nil and actor_str(p.npc, "general_trade_u_got_money") ~= "yes"
    end,
    run = function(p)
        if not p.npc or actor_str(p.npc, "general_trade_u_got_money") == "yes" then
            return false
        end
        local actor = resolve_actor(p)
        if actor then
            local payout = math.floor(global_num("wave_number") * global_num("wave_money_modifier"))
            services.characters.adjust(actor, { cash = -payout })
        end
        services.variables.set(p.npc, "general_trade_u_got_money", "yes")
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.prevent_death",
    kind = "action",
    params = { actor = "character?" },
    when = function(_)
        return global_num("revivication_counter") >= 1
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not actor or global_num("revivication_counter") < 1 then
            return { prevent_death = false }
        end
        for _, eff_id in ipairs(PREVENT_DEATH_CLEAR_EFFECTS) do
            local eg = safe_id("effect", eff_id)
            if eg then
                services.effects.remove(actor, eg, nil)
            end
        end
        local snap_r = services.characters.snapshot(actor)
        local pain = snap_r.ok and snap_r.value and snap_r.value.creature and snap_r.value.creature.pain or 0
        if pain ~= 0 then
            services.characters.adjust(actor, { pain = -math.floor(pain) })
        end
        services.needs.set(actor, { sleepiness = 0, stamina = 8500 })
        services.variables.set_global("revivication_counter", global_num("revivication_counter") - 1)
        local spell_gid = safe_id("spell", "remove_opponents")
        if spell_gid then
            services.characters.cast_spell(actor, spell_gid)
        end
        ccb.presentation.notice(services.translate(
            "For an instant that is also an eternity, you exist only in an empty void.  Then you feel something vast, alien, and merciless reach through a preexisting connection to give you just enough energy to exist.  Its motives for doing so are not likely to be benign."))
        for _, bp_id in ipairs(REVIVE_BODY_PARTS) do
            local bp_gid = safe_id("body_part", bp_id)
            if bp_gid then
                local hp_r = services.characters.hp(actor, bp_gid)
                local cur_hp = (hp_r.ok and hp_r.value) or 0
                services.characters.set_hp(actor, bp_gid, math.floor(math.max(cur_hp, 100) + 0.5), true)
            end
        end
        return { prevent_death = true }
    end,
})

for _, faction in ipairs(WAVE_FACTIONS) do
    hooks.define({
        id = faction.hook,
        kind = "action",
        params = { actor = "character?" },
        when = function(_)
            return global_num(faction.flag) == 1
        end,
        run = function(p)
            local actor = resolve_actor(p)
            if global_num(faction.flag) == 1 then
                for _, entry in ipairs(faction.groups) do
                    spawn_group(actor, entry[1], entry[2])
                end
                return true
            else
                hooks.call("defense_mode:defense_waves.wave_spawn_fallback", { actor = actor })
                return false
            end
        end,
    })
end

hooks.define({
    id = "defense_mode:defense_waves.wave_spawn_fallback",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        -- Pick uniformly among enabled factions in one step instead of recursive retry.
        local eligible = {}
        for _, faction in ipairs(WAVE_FACTIONS) do
            if hooks.query(faction.hook, { actor = actor }) then
                eligible[#eligible + 1] = { hook = faction.hook, weight = 1 }
            end
        end
        if #eligible == 0 then
            return false
        end
        return pick_weighted(actor, eligible)
    end,
})

for _, special in ipairs(SPECIAL_WAVES) do
    hooks.define({
        id = special.hook,
        kind = "action",
        params = { actor = "character?" },
        when = function(_)
            return global_num("wave_number") == special.wave
        end,
        run = function(p)
            if global_num("wave_number") ~= special.wave then
                return false
            end
            spawn_group(resolve_actor(p), special.group, 3)
            ccb.presentation.notice(services.translate(special.notice))
            return true
        end,
    })
end

hooks.define({
    id = "defense_mode:defense_waves.wave_special_decider",
    kind = "action",
    params = { actor = "character?" },
    when = function(_)
        local w = global_num("wave_number")
        return global_num("special_waves_allowed") == 0 and (w == 5 or w == 15 or w == 30)
    end,
    run = function(p)
        local actor = resolve_actor(p)
        local w = global_num("wave_number")
        if global_num("special_waves_allowed") == 0 and (w == 5 or w == 15 or w == 30) then
            for _, special in ipairs(SPECIAL_WAVES) do
                hooks.call(special.hook, { actor = actor })
            end
            return true
        else
            hooks.call("defense_mode:defense_waves.wave_spawn_fallback", { actor = actor })
            return false
        end
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.wave_control",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        teleport_to_spawnpoint(actor)
        services.variables.set_global("wave_number", global_num("wave_number") + 1)
        services.messages.add(expand_for_actor("Welcome to wave <global_val:wave_number>!", actor), "bad")
        hooks.call("defense_mode:defense_waves.wave_special_decider", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "defense_mode:defense_waves.game_start_final_setup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        ccb.presentation.notice(services.translate("Get ready for the first wave, it's not that far away!"))
        hooks.call("defense_mode:defense_waves.wave_control", { actor = resolve_actor(p) })
        return true
    end,
})

ccb.runtime.handler("defense_mode:on_avatar_fatal", function(payload)
    local actor = (payload and payload.character) or services.characters.avatar()
    local res = hooks.call("defense_mode:defense_waves.prevent_death", { actor = actor })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "defense_mode:on_avatar_fatal")

hooks.every({
    id = "defense_mode:defense_waves.random_event",
    scope = "character",
    avatar_only = true,
    interval = function(_)
        return rand_int(172800, 345600)
    end,
    deact_key = "eoc_deact:DEFENSE_MODE_RANDOM_EVENT",
    legacy_due_key = "__ccb_recurring_11975214910983290434",
})

hooks.every({
    id = "defense_mode:defense_waves.caravan_spawn",
    scope = "world",
    interval = function(_)
        return rand_int(172800, 345600)
    end,
    start_key = "eoc_glob_started:defense_mode_caravan_spawn",
    deact_key = "eoc_deact:defense_mode_caravan_spawn",
})

hooks.every({
    id = "defense_mode:defense_waves.fortress_trap",
    scope = "world",
    interval = 100,
    start_key = "eoc_glob_started:DEFENSE_MODE_FORTRESS_TRAP",
    deact_key = "eoc_deact:DEFENSE_MODE_FORTRESS_TRAP",
})

hooks.every({
    id = "defense_mode:defense_waves.wave_control",
    scope = "world",
    interval = function(_)
        return rand_int(43200, 86400)
    end,
    start_key = "eoc_glob_started:DEFENSE_MODE_WAVE_CONTROL",
    deact_key = "eoc_deact:DEFENSE_MODE_WAVE_CONTROL",
})
