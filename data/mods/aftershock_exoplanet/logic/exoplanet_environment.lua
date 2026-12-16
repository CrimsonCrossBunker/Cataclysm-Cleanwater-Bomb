--- Exoplanet environment, cryosuit, chem rigs, blood-brain heal, and night flavor hooks.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function can_medigel_add(p)
    return H.has_effect(p.actor, "afs_medigel_eff_trigger") and p.effect == "disinfected"
end

local function can_medigel_remove(p)
    local bp = type(p.bodypart) == "string" and p.bodypart or ""
    return p.effect == "disinfected" and H.has_effect(p.actor, "afs_medigel_eff", bp)
end

local function is_stimpack(p)
    return p.itype == "afs_stimpack"
end

local function has_blood_brain(p)
    return H.has_bionic(p.actor, "afs_bio_blood_brain")
end

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_medigel_add",
    kind = "action",
    params = {
        actor = "creature?",
        bodypart = "any?",
        effect = "any?",
    },
    when = can_medigel_add,
    run = function(p)
        if not can_medigel_add(p) then
            return false
        end
        local bp = type(p.bodypart) == "string" and p.bodypart or ""
        H.set_var(p.actor, "heal_part", bp)
        H.add_effect(p.actor, "afs_medigel_eff", 259200, bp)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_medigel_remove",
    kind = "action",
    params = {
        actor = "creature?",
        bodypart = "any?",
        effect = "any?",
    },
    when = can_medigel_remove,
    run = function(p)
        if not can_medigel_remove(p) then
            return false
        end
        local bp = type(p.bodypart) == "string" and p.bodypart or ""
        H.remove_effect(p.actor, "afs_medigel_eff", bp ~= "" and bp or nil)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_stimpack",
    kind = "action",
    params = {
        actor = "creature?",
        itype = "any?",
    },
    when = is_stimpack,
    run = function(p)
        if not is_stimpack(p) then
            return false
        end
        if p.actor then
            services.needs.relieve_pain(
                p.actor,
                80,
                services.types.id("effect", "afs_stimpack_thermal_relief"),
                services.time.duration_from_turns(2400)
            )
            H.set_char_val_extra(p.actor, "stamina", 2500, "+=")
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_cryosuit_ui_eoc",
    kind = "action",
    params = {
        actor = "creature?",
        spell_level = "number?",
        target = "creature?",
    },
    run = function(p)
        if not p.actor then
            return false
        end
        local wr = services.inventory.worn_items(p.actor)
        for _, item in ipairs((wr.ok and wr.value) or {}) do
            hooks.call("aftershock_exoplanet:cybernetics_hacking.update_ui", {
                actor = p.actor,
                target_item = item,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_blood_brain_heal",
    kind = "action",
    params = {
        actor = "creature?",
    },
    when = has_blood_brain,
    run = function(p)
        if not has_blood_brain(p) then
            return { prevent_death = false }
        end
        H.set_char_hp(p.actor, "head", 1, "=")
        if p.actor then
            services.characters.prevent_death(p.actor)
        end
        return { prevent_death = true }
    end,
}

local CHEM_RIG_HOOKS = {
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chembaseline",
        remove_eff = "decreased_performance",
        morale = { 20, 60 },
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemspeed",
        remove_eff = "post_speed_injection",
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing",
        remove_effs = { "afs_chemhealing_thermal_relief", "post_healing_injection" },
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemstrength",
        remove_eff = "post_strength_injection",
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_baseline",
        effects = { { "decreased_performance", 21600 }, { "disrupted_sleep", 28800 } },
        morale = { -20, -60 },
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_healing",
        remove_eff = "afs_chemhealing_thermal_relief",
        effects = { { "post_healing_injection", 21600, "torso" } },
        sleepiness = 80,
        morale = { -20, -60 },
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_speed",
        effects = { { "post_speed_injection", 21600 }, { "disrupted_sleep", 28800 } },
        morale = { -20, -60 },
    },
    {
        id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_strength",
        effects = { { "post_strength_injection", 21600 } },
        sleepiness = 80,
        morale = { -20, -60 },
    },
}

for _, spec in ipairs(CHEM_RIG_HOOKS) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = {
            actor = "creature?",
        },
        run = function(p)
            if spec.remove_eff then
                H.remove_effect(p.actor, spec.remove_eff)
            end
            for _, eff_id in ipairs(spec.remove_effs or {}) do
                H.remove_effect(p.actor, eff_id)
            end
            for _, eff in ipairs(spec.effects or {}) do
                H.add_effect(p.actor, eff[1], eff[2], eff[3])
            end
            if spec.sleepiness then
                H.set_char_val_extra(p.actor, "sleepiness", spec.sleepiness, "+=")
            end
            if spec.morale then
                H.add_morale(p.actor, "morale_afs_drugs", spec.morale[1], spec.morale[2], 129600, 86400)
            end
            return true
        end,
    }
end

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing_pkill",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function(p)
        if p.actor and services.random.native_int(0, 39) == 0 then
            services.needs.relieve_pain(
                p.actor,
                1,
                services.types.id("effect", "afs_chemhealing_thermal_relief"),
                services.time.duration_from_turns(120)
            )
            return true
        end
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:exoplanet_environment.afs_night_messages",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function(p)
        if not H.rand_prob(1, 3) then
            return false
        end
        if not services.gameplay.environment.is_night() then
            return false
        end
        local snap = H.char_snap(p.actor)
        local cur_w = services.weather.current()
        local w_val = cur_w and cur_w.weather and cur_w.weather.value
        if (snap and snap.senses and snap.senses.can_see ~= false)
            and w_val == "clear"
            and (snap and snap.creature and snap.creature.outside == true)
        then
            H.msg(services.snippets.native_random("AFS_NIGHT_MESSAGES_1") or "", "neutral")
            return true
        end
        return false
    end,
}

hooks.every {
    id = "aftershock_exoplanet:exoplanet_environment.afs_night_messages",
    scope = "character",
    avatar_only = true,
    interval = function(_)
        return math.max(1, math.min(31536000, H.rand_int(28800, 259200)))
    end,
    deact_key = "eoc_deact:afs_night_messages",
    legacy_due_key = "__ccb_recurring_4155704081314398901",
}
