--- Native game:* event subscriptions and on_avatar_fatal intercept hook for dda.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function resolve_actor_and_data(payload)
    local p = type(payload) == "table" and payload or nil
    local actors = p and p.actors or nil
    local actor = (actors and (
        actors.speaker
        or actors.character
        or actors.avatar_id
        or actors.attacker
        or actors.killer
        or actors.npc
    )) or (p and p.character) or services.characters.avatar()
    return actor, (p and p.data) or {}
end

local function call_actor_hooks(hook_ids, actor)
    if not actor then
        return
    end
    local args = { actor = actor }
    for i = 1, #hook_ids do
        hooks.call(hook_ids[i], args)
    end
end

local SIMPLE_ACTOR_EVENTS = {
    {
        event = "game:character_attempt_to_fall_asleep",
        handler = "dda:ev_character_attempt_to_fall_asleep",
        hooks = { "dda:bionics_mutations.pre_threshold_spider_sleep_mutation" },
    },
    {
        event = "game:character_radioactively_mutates",
        handler = "dda:ev_character_radioactively_mutates",
        hooks = { "dda:bionics_mutations.radiation_mutation" },
    },
    {
        event = "game:character_wakes_up",
        handler = "dda:ev_character_wakes_up",
        hooks = {
            "dda:character_needs.give_nightmares",
            "dda:character_needs.give_health_message",
        },
    },
}

for i = 1, #SIMPLE_ACTOR_EVENTS do
    local spec = SIMPLE_ACTOR_EVENTS[i]
    ccb.runtime.handler(spec.handler, function(payload)
        local actor = resolve_actor_and_data(payload)
        call_actor_hooks(spec.hooks, actor)
    end)
    ccb.runtime.on(spec.event, spec.handler)
end

ccb.runtime.handler("dda:ev_character_gains_effect", function(payload)
    local actor, data = resolve_actor_and_data(payload)
    if not actor then
        return
    end
    local eff = data.effect
    hooks.call("dda:bionics_mutations.dermatik_visible_init", {
        actor = actor,
        bodypart = data.bodypart,
        effect = eff,
    })
    hooks.call("dda:character_needs.boomered_apply_conjunctivitis", {
        actor = actor,
        bodypart = data.bodypart,
        effect = eff,
    })
    hooks.call("dda:character_needs.boomer_bile_affliction", {
        actor = actor,
        effect = eff,
    })
end)
ccb.runtime.on("game:character_gains_effect", "dda:ev_character_gains_effect")

ccb.runtime.handler("dda:ev_character_loses_effect", function(payload)
    local actor, data = resolve_actor_and_data(payload)
    if not actor then
        return
    end
    hooks.call("dda:bionics_mutations.dermatik_birth", {
        actor = actor,
        effect = data.effect,
    })
end)
ccb.runtime.on("game:character_loses_effect", "dda:ev_character_loses_effect")

local GAIN_MUTATION_HOOKS = {
    "dda:bionics_mutations.mute_bird_gain",
    "dda:bionics_mutations.mute_cephalopod_gain",
    "dda:bionics_mutations.mute_gastropod_gain",
    "dda:bionics_mutations.mute_insect_gain",
    "dda:bionics_mutations.mute_slime_gain",
    "dda:bionics_mutations.mute_dexterous_paws_gain",
}

ccb.runtime.handler("dda:ev_gains_mutation", function(payload)
    local actor, data = resolve_actor_and_data(payload)
    if not actor then
        return
    end
    local args = { actor = actor, trait = data.trait }
    for i = 1, #GAIN_MUTATION_HOOKS do
        hooks.call(GAIN_MUTATION_HOOKS[i], args)
    end
end)
ccb.runtime.on("game:gains_mutation", "dda:ev_gains_mutation")

local LOSE_MUTATION_HOOKS = {
    "dda:bionics_mutations.mute_beak_lose_1",
    "dda:bionics_mutations.mute_gastropod_lose_1",
    "dda:bionics_mutations.dextrous_paws_lose",
    "dda:bionics_mutations.ink_gland_ink_cleanup",
}

ccb.runtime.handler("dda:ev_loses_mutation", function(payload)
    local actor, data = resolve_actor_and_data(payload)
    if not actor then
        return
    end
    local args = { actor = actor, trait = data.trait }
    for i = 1, #LOSE_MUTATION_HOOKS do
        hooks.call(LOSE_MUTATION_HOOKS[i], args)
    end
end)
ccb.runtime.on("game:loses_mutation", "dda:ev_loses_mutation")

ccb.runtime.handler("dda:on_avatar_fatal", function(payload)
    local actor = (type(payload) == "table" and payload.character) or services.characters.avatar()
    if not actor then
        return true
    end
    local res = hooks.call("dda:random_encounters.event_character_dies_test", { actor = actor })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "dda:on_avatar_fatal")
