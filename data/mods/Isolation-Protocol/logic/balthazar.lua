local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local HEALEXTRAS_VITAMINS = {
    "redcells",
    "bad_food",
    "blood",
    "instability",
}

local HEALEXTRAS_CLEAR_EFFECTS = {
    "corroding",
    "onfire",
    "dazed",
    "stunned",
    "venom_blind",
    "formication",
    "frostbite",
    "frostbite_recovery",
    "wet",
    "slimed",
    "migo_atmosphere",
    "fetid_goop",
    "sap",
    "nausea",
    "bleed",
    "fungus",
    "dermatik",
    "bloodworms",
    "paincysts",
    "brainworms",
    "tapeworm",
    "blind",
    "poison",
    "venom_dmg",
    "venom_weaken",
    "stung",
    "badpoison",
    "foodpoison",
    "paralyzepoison",
    "tetanus",
    "rat_bite_fever",
    "infected",
    "asthma",
    "common_cold",
    "flu",
    "pre_flu",
    "pre_common_cold",
    "VITRIFYING",
}

local BALTHAZAR_COMPAT_NOOPS = {
    "isolation_protocol:balthazar.fix_magiclysm_problems",
    "isolation_protocol:balthazar.fix_mind_over_matter_problems",
    "isolation_protocol:balthazar.fix_xedra_evolved_problems",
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

local function add_balthazar_aid(delta)
    local next_val = math.min(40, global_num("iso_balthazar_aid_value") + delta)
    services.variables.set_global("iso_balthazar_aid_value", next_val)
end

local function expand_for_actor(text, actor)
    local tr = services.translate(text)
    local r = services.text.expand_for(tr, actor, nil, nil, nil, actor == nil)
    if r.ok and type(r.value) == "string" then
        return r.value
    end
    return tr
end

local function cast_spell(actor, spell_id, opts)
    local gid = safe_id("spell", spell_id)
    if actor and gid then
        services.characters.cast_spell(actor, gid, opts)
    end
end

local function creature_difficulty(target)
    if not target then
        return 0
    end
    local r = services.creatures.snapshot(target)
    return (r.ok and r.value and r.value.difficulty) or 0
end

for _, hook_id in ipairs(BALTHAZAR_COMPAT_NOOPS) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(_)
            return true
        end,
    })
end

hooks.define({
    id = "isolation_protocol:balthazar.healextras",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        if not actor then
            return false
        end
        local snap_r = services.characters.snapshot(actor)
        local snap = snap_r.ok and snap_r.value or nil
        local needs = snap and snap.needs or nil
        local stored_kcal = (needs and needs.stored_kcal) or 0
        local thirst = (needs and needs.thirst) or 0
        local pain = (snap and snap.creature and snap.creature.pain) or 0

        services.needs.set_calories(actor, math.floor(math.max(stored_kcal, 9000) + 0.5))
        services.needs.set(actor, {
            thirst = math.floor(math.min(thirst, 800) + 0.5),
            radiation = 0,
            painkiller = 0,
        })
        for _, vit_id in ipairs(HEALEXTRAS_VITAMINS) do
            local vg = safe_id("vitamin", vit_id)
            if vg then
                services.needs.set_vitamin(actor, vg, 0)
            end
        end
        if pain ~= 0 then
            services.characters.adjust(actor, { pain = -math.floor(pain) })
        end
        local panacea_gid = safe_id("effect", "panacea")
        if panacea_gid then
            services.effects.add(actor, panacea_gid, services.time.duration_from_turns(30), { intensity = 1 })
        end
        for _, wound_id in ipairs({ "thermal_blister", "thermal_burn" }) do
            local wg = safe_id("wound", wound_id)
            if wg then
                services.wounds.remove_all_parts(actor, wg)
            end
        end
        for _, eff_id in ipairs(HEALEXTRAS_CLEAR_EFFECTS) do
            local eg = safe_id("effect", eff_id)
            if eg then
                services.effects.remove(actor, eg, nil)
            end
        end
        services.time.reschedule("vitrified_farm_escape_key", services.time.duration_from_turns(0))
        for _, compat_hook in ipairs(BALTHAZAR_COMPAT_NOOPS) do
            hooks.call(compat_hook, { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.start_shield",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        services.messages.add(expand_for_actor("<BALTHAZAR_SHIELD>", actor), "neutral")
        services.variables.set_global("iso_balthazar_aid_value", global_num("iso_balthazar_aid_value") - 20)
        cast_spell(actor, "spawn_blackfire_shield", { hit_self = true })
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.start_bcontrol",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        services.messages.add(expand_for_actor("<BALTHAZAR_CONTROL_PLAYER>", actor), "neutral")
        services.variables.set_global("iso_balthazar_aid_value", global_num("iso_balthazar_aid_value") - 12)
        services.variables.set_global("balthazar_control", 1)
        hooks.schedule(120, "isolation_protocol:balthazar.end_bcontrol", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.end_bcontrol",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        services.messages.add(expand_for_actor("<BALTHAZAR_CONTROL_TERMINATED>", actor), "neutral")
        services.variables.set_global("balthazar_control", 0)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.start_blackfire",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        services.messages.add(expand_for_actor("<BALTHAZAR_COMBAT_STARTED>", actor), "neutral")
        services.variables.set_global("iso_balthazar_aid_value", global_num("iso_balthazar_aid_value") - 25)
        local delay = 2
        if global_num("bossfight_active") == 1 then
            services.messages.add(expand_for_actor("<BALTHAZAR_COMBAT_TARGET_BOSS>", actor), "neutral")
            delay = 120
        end
        hooks.schedule(delay, "isolation_protocol:balthazar.blackfire_execute", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.blackfire_execute",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        ccb.presentation.notice(expand_for_actor("<BALTHAZAR_BLACKFIRE_COMPLETED>", actor))
        cast_spell(actor, "iso_blackfire_blast", { hit_self = true, min_level = 2 })
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.talk_balthazar_finish_integration",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "ISO_BALTHAZAR_INTEGRATED")
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.on_kill_balthazar_aid",
    kind = "action",
    params = { actor = "character?", victim = "creature?" },
    when = function(p)
        return creature_difficulty(p and p.victim or nil) >= 30
    end,
    run = function(p)
        if creature_difficulty(p and p.victim or nil) < 30 then
            return false
        end
        add_balthazar_aid(1)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:balthazar.balthazar_prevent_death",
    kind = "action",
    params = { actor = "character?" },
    when = function(_)
        return global_num("iso_balthazar_aid_value") > 30
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not actor or global_num("iso_balthazar_aid_value") <= 30 then
            return { prevent_death = false }
        end
        services.characters.prevent_death(actor)
        services.characters.set_hp_group(actor, "ALL", 999)
        hooks.call("isolation_protocol:balthazar.healextras", { actor = actor })
        services.variables.set_global("iso_balthazar_aid_value", global_num("iso_balthazar_aid_value") - 30)
        cast_spell(actor, "iso_blackfire_blast", { hit_self = true, min_level = 1 })
        services.messages.add(
            services.translate("You convulse violently as Balthazar tears you from the jaws of death."),
            "neutral")
        ccb.presentation.notice(expand_for_actor("<BALTHAZAR_REVIVE_PLAYER>", actor))
        return { prevent_death = true }
    end,
})

ccb.runtime.handler("isolation_protocol:balthazar_on_kill", function(payload)
    local actors = (payload and payload.actors) or {}
    local killer = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc or services.characters.avatar()
    local victim = actors.interlocutor or actors.item or actors.victim or nil
    hooks.call("isolation_protocol:balthazar.on_kill_balthazar_aid", {
        actor = killer,
        victim = victim,
    })
end)
ccb.runtime.on("game:character_kills_monster", "isolation_protocol:balthazar_on_kill")

ccb.runtime.handler("isolation_protocol:on_avatar_fatal", function(payload)
    local actor = (payload and payload.character) or services.characters.avatar()
    local res = hooks.call("isolation_protocol:balthazar.balthazar_prevent_death", { actor = actor })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "isolation_protocol:on_avatar_fatal")
