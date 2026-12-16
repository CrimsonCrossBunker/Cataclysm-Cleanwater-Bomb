--- Portal Dependent trait acceptance/rejection cycles, dungeon rewards, and message/stat effects.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local PORTAL_WEATHER_IDS = {
    portal_storm = true,
    early_portal_storm = true,
    near_portal_storm = true,
    distant_portal_storm = true,
}

local function is_portal_weather()
    return PORTAL_WEATHER_IDS[helpers.weather_id()] == true
end

local function is_outside(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.creature ~= nil and s.creature.outside == true
end

local function can_see(actor)
    local s = helpers.char_snap(actor)
    return s == nil or s.senses == nil or s.senses.can_see ~= false
end

local function is_awake(p)
    return not helpers.has_effect(helpers.resolve_actor(p), "sleep")
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance_1",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You suddenly feel a weight you didn't know you had on you, being lifted away.", "good", actor)
        if actor then
            services.characters.adjust(actor, { pain = -5 })
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance_2",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You suddenly feel wakeful and energized, as if something that was slowing you down is now gone.", "good", actor)
        helpers.set_char_val_extra(actor, "sleepiness", 20, "-=")
        helpers.set_char_val_extra(actor, "stamina", 20, "+=")
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance_3",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You suddenly feel as if invisible shackles are being lifted away…", "good", actor)
        helpers.add_morale(actor, "morale_feeling_good", 20, 40, 3600, 3600)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance_4",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = is_portal_weather,
    run = function(p)
        if not is_portal_weather() then
            return false
        end
        local actor = helpers.resolve_actor(p)
        if is_outside(actor) then
            helpers.msg("You suddenly feel a profound sense of belonging take root inside you, spreading throughout your body.  It fades quickly, but something warm remains…", "good", actor)
            helpers.grant_trait(actor, "REALITY_GRASP")
        else
            helpers.msg("You suddenly feel a profound sense of belonging take root inside you, but then abruptly grow cold.  You reach out for it, but it's gone now, taken away by the indoors.  You long for the sky…", "warning", actor)
        end
        return true
    end,
}

local ACCEPTANCE_LATE = {
    { weight = 4, hook = "dda:portal_storm.portal_dependent_acceptance_1" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_acceptance_2" },
    { weight = 2, hook = "dda:portal_storm.portal_dependent_acceptance_3" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_acceptance_4" },
}
local ACCEPTANCE_EARLY = {
    { weight = 2, hook = "dda:portal_storm.portal_dependent_acceptance_1" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_acceptance_2" },
}

-- Omit `when` because both branches run weighted picks.
hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance_timer",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local late = (services.time.calendar().now.turns_since_cataclysm / 86400) >= 60
        local picked = helpers.weighted_pick(late and ACCEPTANCE_LATE or ACCEPTANCE_EARLY)
        if picked then
            hooks.call(picked.hook, { actor = actor })
        end
        return late
    end,
}

local function can_pd_acceptance(p)
    return not helpers.has_trait(helpers.resolve_actor(p), "REALITY_GRASP")
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_acceptance",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_pd_acceptance,
    run = function(p)
        if not can_pd_acceptance(p) then
            return false
        end
        hooks.call("dda:portal_storm.portal_dependent_acceptance_timer", { actor = helpers.resolve_actor(p) })
        return true
    end,
}

local PD_REWARDS = {
    {
        id = "dda:portal_storm.portal_dependent_dungeon_reward_0",
        msg = "You feel invigorated by what you just experienced, so…  What is this feeling of regret for leaving that place?",
        morale_b = 20, morale_m = 40, morale_d = 7200, morale_dec = 3600,
    },
    {
        id = "dda:portal_storm.portal_dependent_dungeon_reward_1",
        msg = "You feel like the shackles of your body are loosening a little.  The world seems to accept your distorted presence for now.  You wonder if what you currently feel would have been greater if only you had gone deeper…",
        morale_b = 20, morale_m = 40, morale_d = 10800, morale_dec = 4800,
        eff_dur = 172800,
    },
    {
        id = "dda:portal_storm.portal_dependent_dungeon_reward_2",
        msg = "You suddenly feel in calm, your body a little faster, and your surroundings less hostile than what you remember.  Before this new sensation passes away though, you hear a little voice in your head saying \"deeper…\"",
        morale_b = 20, morale_m = 40, morale_d = 14400, morale_dec = 6000,
        eff_dur = 432000, eff_int = 2,
    },
    {
        id = "dda:portal_storm.portal_dependent_dungeon_reward_3",
        msg = "You return to your reality with a sense of ecstasy, your body feels great, your shackles have come loose and you feel powerful because of it.  But you can feel it, this exhilarating feeling is only the beginning, you need to go deeper…",
        morale_b = 25, morale_m = 40, morale_d = 15600, morale_dec = 7200,
        eff_dur = 691200, eff_int = 3,
    },
    {
        id = "dda:portal_storm.portal_dependent_dungeon_reward_4",
        msg = "You feel in communion with the world around you, the world is no longer rejecting you, at least for now, YOU are rejecting IT.  Your whole body craves for what you could have gained if only you had gone a little deeper…",
        morale_b = 25, morale_m = 40, morale_d = 16800, morale_dec = 8400,
        eff_dur = 950400, eff_int = 4,
    },
}

for _, r in ipairs(PD_REWARDS) do
    hooks.define {
        id = r.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.msg(r.msg, "good", actor)
            helpers.add_morale(actor, "morale_feeling_good", r.morale_b, r.morale_m, r.morale_d, r.morale_dec)
            if r.eff_dur then
                helpers.add_effect(actor, "pd_strengthened_reality", r.eff_dur, nil, r.eff_int)
            end
            return true
        end,
    }
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_dungeon_reward_5",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "REALITY_GRASP") then
            helpers.msg("You suddenly feel a profound sense of belonging take root inside you, spreading throughout your body.  It fades quickly, but something warm remains…", "good", actor)
            helpers.grant_trait(actor, "REALITY_GRASP")
        else
            helpers.msg("You suddenly feel a profound sense of belonging take root inside you, temporally amplifying your grasp of reality.  For some time you will be the master of your surroundings.", "good", actor)
            helpers.add_effect(actor, "pd_strengthened_reality", 1209600, nil, 4)
        end
        helpers.add_morale(actor, "morale_feeling_good", 30, 60, 18000, 9000)
        return true
    end,
}

local REWARD_POOLS = {
    [0] = { { weight = 16, hook = "dda:portal_storm.portal_dependent_dungeon_reward_0" }, { weight = 3, hook = "dda:portal_storm.portal_dependent_dungeon_reward_1" }, { weight = 1, hook = "dda:portal_storm.portal_dependent_dungeon_reward_2" } },
    [1] = { { weight = 6, hook = "dda:portal_storm.portal_dependent_dungeon_reward_0" }, { weight = 12, hook = "dda:portal_storm.portal_dependent_dungeon_reward_1" }, { weight = 2, hook = "dda:portal_storm.portal_dependent_dungeon_reward_2" } },
    [2] = { { weight = 1, hook = "dda:portal_storm.portal_dependent_dungeon_reward_0" }, { weight = 5, hook = "dda:portal_storm.portal_dependent_dungeon_reward_1" }, { weight = 12, hook = "dda:portal_storm.portal_dependent_dungeon_reward_2" }, { weight = 2, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" } },
    [3] = { { weight = 2, hook = "dda:portal_storm.portal_dependent_dungeon_reward_1" }, { weight = 5, hook = "dda:portal_storm.portal_dependent_dungeon_reward_2" }, { weight = 12, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" }, { weight = 1, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" } },
    [4] = { { weight = 2, hook = "dda:portal_storm.portal_dependent_dungeon_reward_2" }, { weight = 6, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" }, { weight = 12, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" } },
    [5] = { { weight = 6, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" }, { weight = 10, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" }, { weight = 4, hook = "dda:portal_storm.portal_dependent_dungeon_reward_5" } },
    [6] = { { weight = 4, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" }, { weight = 8, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" }, { weight = 8, hook = "dda:portal_storm.portal_dependent_dungeon_reward_5" } },
    [7] = { { weight = 1, hook = "dda:portal_storm.portal_dependent_dungeon_reward_3" }, { weight = 6, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" }, { weight = 13, hook = "dda:portal_storm.portal_dependent_dungeon_reward_5" } },
    [8] = { { weight = 2, hook = "dda:portal_storm.portal_dependent_dungeon_reward_4" }, { weight = 18, hook = "dda:portal_storm.portal_dependent_dungeon_reward_5" } },
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_dungeon_reward",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local pool = REWARD_POOLS[helpers.global_num("portal_dungeon_level")]
        if pool then
            local picked = helpers.weighted_pick(pool)
            if picked then
                hooks.call(picked.hook, { actor = helpers.resolve_actor(p) })
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_dungeon_final_reward",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local lvl = helpers.global_num("portal_dungeon_level")
        if lvl == 9 then
            hooks.call("dda:portal_storm.portal_dependent_dungeon_reward_5", { actor = actor })
        elseif lvl >= 5 and lvl <= 8 then
            local picked = helpers.weighted_pick(REWARD_POOLS[lvl])
            if picked then
                hooks.call(picked.hook, { actor = actor })
            end
        end
        return true
    end,
}

local function is_portal_dependent(p)
    return helpers.has_trait(helpers.resolve_actor(p), "PORTAL_DEPENDENT")
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_dungeon",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = is_portal_dependent,
    run = function(p)
        if not is_portal_dependent(p) then
            return false
        end
        hooks.call("dda:portal_storm.portal_dependent_dungeon_reward", { actor = helpers.resolve_actor(p) })
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dependent_damage_constant", msg = "Your vision suddenly fills with cold sparks.  You feel so alone…", effect = "pd_rejection", dur = 900, int = 2 },
    { id = "dda:portal_storm.portal_dependent_downed", msg = "Gravity suddenly exerts immense pressure, forcing you to the ground!", effect = "downed", dur = 1 },
    { id = "dda:portal_storm.portal_dependent_pain_constant", msg = "Faint sparks surround your body as you suffer with every action you take, as if you weren't intended to do them.", effect = "pd_rejection", dur = 420 },
    { id = "dda:portal_storm.portal_dependent_shakes", msg = "You feel anxious for no reason.", effect = "shakes", dur = 300 },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = is_awake,
        run = function(p)
            if not is_awake(p) then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.msg(spec.msg, "bad", actor)
            helpers.add_effect(actor, spec.effect, spec.dur, nil, spec.int)
            return true
        end,
    }
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_nausea",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You suddenly feel as if your stomach and its contents are fighting.", "bad", actor)
        helpers.add_effect(actor, "nausea", 300, nil, 2)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_pain",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("Faint sparks suddenly appear and disappear around you, as if rejecting your very existence.  Pain flares across your body.", "bad", actor)
        if actor then
            services.characters.adjust(actor, { pain = 10 })
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_stun",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("For a brief moment, you feel rejected by the world.", "bad", actor)
        helpers.add_effect(actor, "stunned", 1)
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dependent_focus_bad", msg = "You try to recall what you were about to do, but you can't focus…", kind = "bad", op = "-=" },
    { id = "dda:portal_storm.portal_dependent_focus_good", msg = "Everything suddenly feels more clear.", kind = "good", op = "+=" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = is_awake,
        run = function(p)
            if not is_awake(p) then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.msg(spec.msg, spec.kind, actor)
            helpers.set_char_val_extra(actor, "focus", 10, spec.op)
            return true
        end,
    }
end

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dependent_morale_bad", msg = "You suddenly feel like you shouldn't be here.", kind = "bad", morale = "morale_feeling_bad", b = -10, m = -30, d = 2400, dec = 600 },
    { id = "dda:portal_storm.portal_dependent_morale_good", msg = "You feel a warm sense of being at home.", kind = "good", morale = "morale_feeling_good", b = 10, m = 20, d = 3600, dec = 3600 },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = is_awake,
        run = function(p)
            if not is_awake(p) then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.msg(spec.msg, spec.kind, actor)
            helpers.add_morale(actor, spec.morale, spec.b, spec.m, spec.d, spec.dec)
            return true
        end,
    }
end

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dependent_dex_bad", msg = "You suddenly feel a sharp pain in your hand.  You reach out to grab it, and miss.", eff = "pd_dex_bad", follow = "dda:portal_storm.portal_dependent_messages_dex_bad" },
    { id = "dda:portal_storm.portal_dependent_int_bad", msg = "You stop to think, but you can't seem to remember about what.", eff = "pd_int_bad", follow = "dda:portal_storm.portal_dependent_messages_int_bad" },
    { id = "dda:portal_storm.portal_dependent_per_bad", msg = "You blink one time, and everything seems bigger.", eff = "pd_per_bad", follow = "dda:portal_storm.portal_dependent_messages_per_bad" },
    { id = "dda:portal_storm.portal_dependent_str_bad", msg = "You suddenly feel feeble.  Your muscles wobble.", eff = "pd_str_bad", follow = "dda:portal_storm.portal_dependent_messages_str_bad" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = is_awake,
        run = function(p)
            if not is_awake(p) then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.msg(spec.msg, "bad", actor)
            helpers.add_effect(actor, spec.eff, 3000)
            hooks.schedule(helpers.rand_int(600, 2400), spec.follow, { actor = actor })
            return true
        end,
    }
end

local STATS_BAD_POOL = {
    { weight = 1, hook = "dda:portal_storm.portal_dependent_str_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_dex_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_per_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_int_bad" },
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_stats_bad",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = is_awake,
    run = function(p)
        if not is_awake(p) then
            return false
        end
        local picked = helpers.weighted_pick(STATS_BAD_POOL)
        if picked then
            hooks.call(picked.hook, { actor = helpers.resolve_actor(p) })
        end
        return true
    end,
}

local function can_pd_snippet_msg(p)
    local actor = helpers.resolve_actor(p)
    return not helpers.has_effect(actor, "sleep") and can_see(actor)
end

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dependent_messages_good", snip = "PORTAL_DEPENDENT_MESSAGES_VARIED_GOOD", kind = "good" },
    { id = "dda:portal_storm.portal_dependent_messages_varied_bad", snip = "PORTAL_DEPENDENT_MESSAGES_VARIED_BAD", kind = "mixed" },
    { id = "dda:portal_storm.portal_dependent_messages_str_bad", snip = "PORTAL_DEPENDENT_MESSAGES_STR_BAD", kind = "mixed" },
    { id = "dda:portal_storm.portal_dependent_messages_dex_bad", snip = "PORTAL_DEPENDENT_MESSAGES_DEX_BAD", kind = "mixed" },
    { id = "dda:portal_storm.portal_dependent_messages_per_bad", snip = "PORTAL_DEPENDENT_MESSAGES_PER_BAD", kind = "mixed" },
    { id = "dda:portal_storm.portal_dependent_messages_int_bad", snip = "PORTAL_DEPENDENT_MESSAGES_INT_BAD", kind = "mixed" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = can_pd_snippet_msg,
        run = function(p)
            if not can_pd_snippet_msg(p) then
                return false
            end
            services.messages.add(services.snippets.native_random(spec.snip) or "", spec.kind)
            return true
        end,
    }
end

local AWAKE_MSG_POOL = {
    { weight = 1, hook = "dda:portal_storm.portal_dependent_messages_varied_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_messages_str_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_messages_dex_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_messages_per_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_messages_int_bad" },
}

-- Omit `when` because sleeping branch plays dream snippet.
hooks.define {
    id = "dda:portal_storm.portal_dependent_messages_bad_awake",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "sleep") then
            local picked = helpers.weighted_pick(AWAKE_MSG_POOL)
            if picked then
                hooks.call(picked.hook, { actor = actor })
            end
            return true
        end
        services.messages.add(services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_DREAMS") or "", "mixed")
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_dependent_messages_bad",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        hooks.call("dda:portal_storm.portal_dependent_messages_bad_awake", { actor = helpers.resolve_actor(p) })
        return true
    end,
}

local PD_ACC_HIGH = {
    { weight = 10, hook = "dda:portal_storm.portal_dependent_messages_good" },
    { weight = 6, hook = "dda:portal_storm.portal_dependent_morale_good" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_focus_good" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_acceptance" },
}
local PD_ACC_LOW = {
    { weight = 10, hook = "dda:portal_storm.portal_dependent_messages_good" },
    { weight = 5, hook = "dda:portal_storm.portal_dependent_morale_good" },
    { weight = 2, hook = "dda:portal_storm.portal_dependent_focus_good" },
}

-- No `when` on portal_dependent_effects_acceptance because eligibility checks RNG.
hooks.define {
    id = "dda:portal_storm.portal_dependent_effects_acceptance",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not (helpers.has_trait(actor, "PORTAL_DEPENDENT") or is_portal_weather() or helpers.has_effect(actor, "pd_strengthened_reality")) then
            helpers.set_var(actor, "eoc_deact:EOC_PORTAL_DEPENDENT_EFFECTS_ACCEPTANCE", 1)
            return false
        end
        local w = helpers.weather_id()
        local active = (w == "portal_storm")
            or (w == "early_portal_storm" and helpers.prob(5, 10))
            or (w == "distant_portal_storm" and helpers.prob(6, 10))
            or (w == "near_portal_storm" and helpers.prob(8, 10))
            or (helpers.has_effect(actor, "pd_strengthened_reality") and helpers.prob(1, 10))
        if not (helpers.has_trait(actor, "PORTAL_DEPENDENT") and active and not helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR")) then
            return false
        end
        local picked = helpers.weighted_pick((helpers.global_num("ps_str") > 4) and PD_ACC_HIGH or PD_ACC_LOW)
        if picked then
            hooks.call(picked.hook, { actor = actor })
        end
        return true
    end,
}

local PD_REJ_BASE = {
    { weight = 18, hook = "dda:portal_storm.portal_dependent_messages_bad" },
    { weight = 6, hook = "dda:portal_storm.portal_dependent_morale_bad" },
    { weight = 5, hook = "dda:portal_storm.portal_dependent_focus_bad" },
    { weight = 4, hook = "dda:portal_storm.portal_dependent_shakes" },
    { weight = 4, hook = "dda:portal_storm.portal_dependent_nausea" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_stun" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_downed" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_stats_bad" },
    { weight = 3, hook = "dda:portal_storm.portal_teleport_stuck_start" },
    { weight = 2, hook = "dda:portal_storm.portal_dependent_pain" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_pain_constant" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_damage_constant" },
}
local PD_REJ_GRASP = {
    { weight = 10, hook = "dda:portal_storm.portal_dependent_messages_bad" },
    { weight = 3, hook = "dda:portal_storm.portal_dependent_morale_bad" },
    { weight = 2, hook = "dda:portal_storm.portal_dependent_focus_bad" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_shakes" },
    { weight = 1, hook = "dda:portal_storm.portal_dependent_nausea" },
}

local function can_pd_rejection(p)
    local actor = helpers.resolve_actor(p)
    return helpers.has_trait(actor, "PORTAL_DEPENDENT")
        and not helpers.has_effect(actor, "pd_strengthened_reality")
        and not is_portal_weather()
        and not helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR")
end

hooks.define {
    id = "dda:portal_storm.portal_dependent_effects_rejection",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_pd_rejection,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "PORTAL_DEPENDENT")
            or helpers.has_effect(actor, "pd_strengthened_reality")
            or is_portal_weather() then
            helpers.set_var(actor, "eoc_deact:EOC_PORTAL_DEPENDENT_EFFECTS_REJECTION", 1)
            return false
        end
        if not can_pd_rejection(p) then
            return false
        end
        local picked = helpers.weighted_pick(helpers.has_trait(actor, "REALITY_GRASP") and PD_REJ_GRASP or PD_REJ_BASE)
        if picked then
            hooks.call(picked.hook, { actor = actor })
        end
        return true
    end,
}

helpers.register_char_recurring({
    {
        hook = "dda:portal_storm.portal_dependent_effects_acceptance",
        interval = { 300, 900 },
        deact_key = "eoc_deact:EOC_PORTAL_DEPENDENT_EFFECTS_ACCEPTANCE",
        legacy_due_key = "__ccb_recurring_10630815317881333714",
    },
    {
        hook = "dda:portal_storm.portal_dependent_effects_rejection",
        interval = { 900, 6000 },
        deact_key = "eoc_deact:EOC_PORTAL_DEPENDENT_EFFECTS_REJECTION",
        legacy_due_key = "__ccb_recurring_16679778520660563490",
    },
})
