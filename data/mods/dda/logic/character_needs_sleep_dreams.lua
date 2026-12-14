-- DDA sleep, dreams, nightmares, hallucinations, and sunrise/sunset morale hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")
local services = ccb.services

-- Cross-mod pure condition queries (Xedra_Evolved overrides these via hooks.override)

hooks.define({
    id = "dda:character_needs.you_are_fair_folk",
    kind = "query",
    params = { actor = "creature?" },
    run = function(_)
        return false
    end,
})

hooks.define({
    id = "dda:character_needs.sunrise_morale_overrides",
    kind = "query",
    params = { actor = "creature?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.sunset_morale_overrides",
    kind = "query",
    params = { actor = "creature?" },
    run = function(_)
        return true
    end,
})

-- Sunrise and sunset morale buffs

local SUN_MORALE_SPECS = {
    {
        id = "dda:character_needs.sunrise_morale_buff",
        override_hook = "dda:character_needs.sunrise_morale_overrides",
        morale_id = "morale_sunrise",
        spiritual_msg = "As you gaze upon the sunrise, you feel enraptured by its ethereal beauty.",
        rare_msg = "The sunrise is especially beautiful today.",
        normal_msg = "The sunrise always makes you a feel a little bit better.",
        cloudy_msg = "The sunrise is hidden behind clouds, but it is still a bright, new day.",
        named_time = "sunrise",
        start_key = "eoc_glob_started:sunrise_morale_buff",
        deact_key = "eoc_deact:sunrise_morale_buff",
    },
    {
        id = "dda:character_needs.sunset_morale_buff",
        override_hook = "dda:character_needs.sunset_morale_overrides",
        morale_id = "morale_sunset",
        spiritual_msg = "As you gaze upon the sunset, you feel enraptured by its ethereal beauty.",
        rare_msg = "The sunset is especially beautiful today.",
        normal_msg = "The sunset always makes you a feel a little bit better.",
        cloudy_msg = "The sunset is hidden behind clouds, but you can still see the pretty amber hue.",
        named_time = "sunset",
        start_key = "eoc_glob_started:sunset_morale_buff",
        deact_key = "eoc_deact:sunset_morale_buff",
    },
}

for i = 1, #SUN_MORALE_SPECS do
    local spec = SUN_MORALE_SPECS[i]
    local function can_sun_morale(p)
        local actor = H.resolve_actor(p)
        return H.dimension() == "default"
            and H.is_outside(actor)
            and H.can_see(actor)
            and hooks.query(spec.override_hook, { actor = actor }) == true
    end

    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_sun_morale,
        run = function(p)
            if not can_sun_morale(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            local wid = H.weather_id()
            if wid == "sunny" or wid == "clear" then
                if H.has_trait(actor, "SPIRITUAL") and H.prob(1, 2) then
                    H.msg(spec.spiritual_msg, "good", actor)
                    H.add_morale(actor, spec.morale_id, 15, 15, 7200, 3600)
                elseif H.prob(1, 5) then
                    H.msg(spec.rare_msg, "good", actor)
                    H.add_morale(actor, spec.morale_id, 15, 15, 7200, 3600)
                else
                    H.msg(spec.normal_msg, "good", actor)
                    H.add_morale(actor, spec.morale_id, 10, 10, 7200, 3600)
                end
            else
                H.msg(spec.cloudy_msg, "good", actor)
                H.add_morale(actor, spec.morale_id, 5, 5, 3600, 1800)
            end
            return true
        end,
    })

    hooks.every({
        id = spec.id,
        scope = "world",
        interval = function(_)
            return math.max(1, math.floor(H.time_until_named(spec.named_time)))
        end,
        start_key = spec.start_key,
        deact_key = spec.deact_key,
    })
end

-- Sleep, dreams, and waking health messages

hooks.define({
    id = "dda:character_needs.reset_dream_counter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        H.set_global("dream_counter", 0)
        return true
    end,
})

local HEALTH_MESSAGES = {
    [-100] = { cat = "health_horrible", msg_type = "bad" },
    [-50] = { cat = "health_very_bad", msg_type = "bad" },
    [-10] = { cat = "health_bad", msg_type = "bad" },
    [10] = { cat = "", msg_type = "neutral" },
    [50] = { cat = "health_good", msg_type = "good" },
    [100] = { cat = "health_very_good", msg_type = "good" },
    [200] = { cat = "health_great", msg_type = "good" },
}

local function can_give_health_message(p)
    local actor = H.resolve_actor(p)
    return not H.has_any_effect(actor, { "pre_common_cold", "common_cold", "pre_flu", "flu" })
        and H.global_num("dream_counter", 0) == 0
end

hooks.define({
    id = "dda:character_needs.give_health_message",
    kind = "action",
    params = { actor = "creature?" },
    when = can_give_health_message,
    run = function(p)
        if not can_give_health_message(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local entry = HEALTH_MESSAGES[H.health(actor)]
        if entry then
            if entry.cat == "" then
                services.messages.add("", entry.msg_type)
            else
                H.msg_snippet(entry.cat, entry.msg_type, actor)
            end
        end
        H.set_global("dream_counter", 1)
        hooks.schedule(1, "dda:character_needs.reset_dream_counter", {})
        return true
    end,
})

local function can_give_nightmares(p)
    local actor = H.resolve_actor(p)
    return H.has_effect(actor, "nightmares") and H.global_num("dream_counter", 0) == 0
end

hooks.define({
    id = "dda:character_needs.give_nightmares",
    kind = "action",
    params = { actor = "creature?" },
    when = can_give_nightmares,
    run = function(p)
        if not can_give_nightmares(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg_snippet("nightmares", "bad", actor)
        H.add_morale(actor, "morale_nightmare", H.rand_int(-30, -15), -30, 3600, 1800)
        H.set_global("dream_counter", 1)
        hooks.schedule(1, "dda:character_needs.reset_dream_counter", {})
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.sleep_addiction",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local cur = H.addiction_sated_turns(actor, "sleeping pill")
        if cur >= 0 or not H.prob(1, 2) then
            return false
        end
        H.set_addiction_sated_turns(actor, "sleeping pill", cur + 1)
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:character_needs.minor_sleep", msg = "You feel sleepy…", delta = 20 },
    { id = "dda:character_needs.sleep", msg = "You feel very sleepy…", delta = 40 },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            H.msg(spec.msg, "neutral", actor)
            H.adjust_needs(actor, "sleepiness", spec.delta)
            return true
        end,
    })
end

-- Hallucinations

local function can_hallucinate_effect(p)
    local actor = H.resolve_actor(p)
    return not H.has_effect(actor, "sleep")
        and not H.has_effect(actor, "took_thorazine")
        and (H.has_trait(actor, "SCHIZOPHRENIC") or H.has_effect(actor, "hallu"))
end

hooks.define({
    id = "dda:character_needs.hallucinate_effect",
    kind = "action",
    params = { actor = "creature?" },
    when = can_hallucinate_effect,
    run = function(p)
        if not can_hallucinate_effect(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.pick_weighted({
            { weight = 10, run = "dda:character_needs.minor_hallucinations" },
            { weight = 6, run = "dda:character_needs.intermediate_hallucinations" },
            { weight = 4, run = "dda:character_needs.bad_hallucinations" },
        }, actor, p)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.minor_hallucinations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.pick_weighted({
            { weight = 75, run = "dda:character_needs.paranoid" },
            { weight = 25, run = "dda:character_needs.grandiose" },
            { weight = 14, run = "dda:random_encounters.self_talk" },
            { weight = 14, run = "dda:items_vehicles.weapon_talk_hallucination" },
            { weight = 12, run = "dda:refugee_factions.false_npc_talk" },
        }, actor, p)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.intermediate_hallucinations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.pick_weighted({
            { weight = 30, run = "dda:random_encounters.self_shout" },
            { weight = 20, run = "dda:random_encounters.hear_false_sound" },
            { weight = 20, run = "dda:character_needs.formication" },
            { weight = 15, run = "dda:character_needs.numbness" },
            { weight = 10, run = "dda:character_needs.shaking" },
        }, actor, p)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.bad_hallucinations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.pick_weighted({
            { weight = 20, run = "dda:character_needs.creature_hallucinations" },
            { weight = 10, run = "dda:character_needs.visuals" },
            { weight = 4, run = "dda:character_needs.hallucination_swarm" },
        }, actor, p)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.paranoid",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg_snippet("schizo_delusion_paranoid", "neutral", actor)
        H.add_morale(actor, "morale_feeling_bad", -20, -100, 1800, 1800)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.grandiose",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg_snippet("schizo_delusion_grandiose", "neutral", actor)
        H.add_morale(actor, "morale_feeling_good", 20, 100, 1800, 1800)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.formication",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg_snippet("schizo_formication", "bad", actor)
        H.add_effect(actor, "formication", 2700, "RANDOM")
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.numbness",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg("You suddenly feel so numb…", "mixed", actor)
        H.add_effect(actor, "pkill1_generic", 900)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.shaking",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_effect(actor, "valium") then
            H.msg("You begin to shake uncontrollably.", "mixed", actor)
            H.add_effect(actor, "shakes", H.rand_int(120, 300))
            return true
        end
        hooks.call("dda:character_needs.intermediate_hallucinations", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "dda:character_needs.visuals",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg("Your vision becomes very distorted…", "bad", actor)
        H.add_effect(actor, "visuals", H.rand_int(15, 60))
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.creature_hallucinations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.rand_int(0, 3) < 3 and H.mons_nearby(actor, nil, 1000) > 0 and H.is_avatar(actor) then
            H.pick_weighted({
                { weight = 1, run = "dda:character_needs.creature_hallucinations" },
                { weight = 1, run = "dda:bionics_mutations.none" },
            }, actor, p)
            return true
        end
        hooks.call("dda:character_needs.creature_hallucinations_fears", { actor = actor })
        return false
    end,
})

local function spawn_fears_population(actor, real_count, min_r, max_r)
    local pos = H.creature_pos(actor)
    local gid = H.safe_id("monster_group", "GROUP_YOUR_FEARS")
    if not (pos and gid) then
        return
    end
    services.spawns.population(gid, pos, {
        count = real_count,
        hallucinations = H.rand_int(0, 2) + 1,
        min_radius = min_r,
        max_radius = max_r,
        outdoor_only = false,
        lifespan = {
            minimum = services.time.duration_from_turns(3600),
            maximum = services.time.duration_from_turns(14400),
        },
    })
end

local function can_creature_hallucinations_fears(p)
    return H.is_avatar(H.resolve_actor(p))
end

hooks.define({
    id = "dda:character_needs.creature_hallucinations_fears",
    kind = "action",
    params = { actor = "creature?" },
    when = can_creature_hallucinations_fears,
    run = function(p)
        if not can_creature_hallucinations_fears(p) then
            return false
        end
        spawn_fears_population(H.resolve_actor(p), 1, 1, 40)
        return true
    end,
})

local function can_hallucination_swarm(p)
    return H.mons_nearby(H.resolve_actor(p), nil, 1000) > 1
end

hooks.define({
    id = "dda:character_needs.hallucination_swarm",
    kind = "action",
    params = { actor = "creature?" },
    when = can_hallucination_swarm,
    run = function(p)
        if not can_hallucination_swarm(p) then
            return false
        end
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.random_hallucinations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_effect(actor, "hallucination_attacks") or not H.prob(1, 6) then
            return false
        end
        if H.mons_nearby(actor, nil, 1000) > 1 then
            spawn_fears_population(actor, 0, 10, 40)
        end
        return true
    end,
})

H.register_char_recurring({
    {
        id = "dda:character_needs.hallucinate_effect",
        interval = function(_) return H.rand_int(7200, 21600) end,
        legacy_due_key = "__ccb_recurring_16976082661691135348",
        deact_key = "eoc_deact:hallucinate_effect",
    },
    {
        id = "dda:character_needs.random_hallucinations",
        interval = function(_) return H.rand_int(3600, 10800) end,
        legacy_due_key = "__ccb_recurring_3337528273708637774",
        deact_key = "eoc_deact:EOC_RANDOM_HALLUCINATIONS",
    },
})
