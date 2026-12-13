local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local core = require("logic.shared.core")
local services = ccb.services

local ARION_EXCLUDED_TRAITS = {
    "ACIDBLOOD",
    "THRESH_CRUSTACEAN",
    "THRESH_INSECT",
    "THRESH_CEPHALOPOD",
    "THRESH_GASTROPOD",
}

local ARION_EXCLUDED_SPECIES = {
    "ZOMBIE", "MAMMAL", "AMPHIBIAN", "BIRD", "CYBORG", "REPTILE", "FISH",
    "KRAKEN", "MUTANT", "NETHER", "MIGO", "FUNGUS", "SLIME", "LEECH_PLANT",
    "INSECT", "CENTIPEDE", "INSECT_FLYING", "SPIDER", "PLANT", "MOLLUSK",
    "WORM", "ROBOT", "HORROR", "ABERRATION",
}

local function target_invalid_for_arion(target)
    if not target then
        return false
    end
    if core.has_flag(target, "BLEED_IMMUNE") or core.has_any_trait(target, ARION_EXCLUDED_TRAITS) then
        return true
    end
    for _, sp in ipairs(ARION_EXCLUDED_SPECIES) do
        if core.has_species(target, sp) then
            return true
        end
    end
    return false
end

ccb.runtime.handler("mon_hit_vampire_feral_attacks_bite_humanoid_vampire_drink_blood_feral", function(payload)
    local params = {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    }
    hooks.call("xedra:vampire.drink_blood", params)
    hooks.call("xedra:vampire.feral_vampire_drink_gain_random_buff", params)
end)

ccb.runtime.handler("mon_when_vampire_feral_attacks_feral_vampire_claw_no_strength_buff", function(payload)
    local attacker = payload and payload.attacker or nil
    return not core.has_flag(attacker, "GRAB_FILTER")
        and not core.has_effect(attacker, "effect_vampire_monster_strength")
end)

ccb.runtime.handler("mon_when_vampire_feral_attacks_feral_vampire_use_random_buff_effect", function(payload)
    local attacker = payload and payload.attacker or nil
    return not (
        core.has_effect(attacker, "effect_vampire_monster_strength")
        or core.has_effect(attacker, "effect_vampire_monster_agility")
        or core.has_effect(attacker, "effect_vampire_monster_resilience")
        or core.has_effect(attacker, "effect_vampire_monster_speed")
    )
end)

ccb.runtime.handler("mon_hit_vampire_feral_attacks_feral_vampire_use_random_buff_feral", function(payload)
    hooks.call("xedra:vampire.feral_vampire_gain_random_buff", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    })
end)

ccb.runtime.handler("mon_hit_vampire_moroi_attacks_bite_humanoid_vampire_drink_blood", function(payload)
    hooks.call("xedra:vampire.drink_blood", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    })
end)

ccb.runtime.handler("mon_when_vampire_moroi_fast_attacks_moroi_vampire_blood_driven_speed", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_vampire_monster_speed")
end)

ccb.runtime.handler("mon_when_vampire_moroi_attacks_moroi_vampire_sanguine_agility_buff", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_vampire_monster_agility")
end)

ccb.runtime.handler("mon_when_vampire_moroi_tough_attacks_moroi_vampire_vigor_mortis_buff", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_vampire_monster_strength")
end)

ccb.runtime.handler("mon_when_vampire_moroi_attacks_moroi_vampire_sanguine_resilience_buff", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_vampire_monster_resilience")
end)

ccb.runtime.handler("mon_when_vampire_moroi_tough_attacks_smash_effect_effect_vampire", function(payload)
    return core.has_effect(payload and payload.attacker or nil, "effect_vampire_monster_strength")
end)

ccb.runtime.handler("mon_when_vampire_moroi_animalistic_attacks_species_feral_effect", function(payload)
    local target = payload and payload.target or nil
    return (target ~= nil or core.has_species(target, "FERAL"))
        and not core.has_effect(target, "effect_vampire_fear_gazed")
end)

ccb.runtime.handler("mon_when_negative_polymorph_arion_attacks_arion_vampire_bite_species", function(payload)
    return target_invalid_for_arion(payload and payload.target or nil)
end)

ccb.runtime.handler("mon_when_negative_polymorph_arion_attacks_arion_blood_drinking_species", function(payload)
    local attacker = payload and payload.attacker or nil
    local target = payload and payload.target or nil
    return core.has_flag(attacker, "GRAB_FILTER")
        and core.has_flag(target, "GRAB")
        and not target_invalid_for_arion(target)
        and not core.has_species(target, "FERAL")
end)

ccb.runtime.handler("mon_hit_negative_polymorph_arion_attacks_arion_blood_drinking_arion", function(payload)
    hooks.call("xedra:vampire.arion_drink_blood", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    })
end)

ccb.runtime.handler("mon_when_negative_polymorph_arion_attacks_arion_blood_drinking_ferals", function(payload)
    local attacker = payload and payload.attacker or nil
    local target = payload and payload.target or nil
    return core.has_flag(attacker, "GRAB_FILTER")
        and core.has_flag(target, "GRAB")
        and core.has_species(target, "FERAL")
end)

ccb.runtime.handler("mon_die_thornhound_outcome_thornhound_death", function(payload)
    hooks.call("xedra:labyrinth_world.thornhound_death", {
        actor = payload and payload.monster or nil,
        target = payload and payload.killer or nil,
    })
end)

ccb.runtime.handler("mon_when_xe_troll_attacks_grab_effect_disarmed_body_part", function(payload)
    return core.has_effect(payload and payload.attacker or nil, "disarmed")
end)

ccb.runtime.handler("mon_when_xe_troll_attacks_troll_weapon_club_is_disarmed", function(payload)
    return transition.test_eoc("is_disarmed", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
    })
end)

ccb.runtime.handler("mon_hit_xe_troll_attacks_troll_weapon_club_xe_troll_hits_you_with_giant", function(payload)
    hooks.call("xedra:labyrinth_world.xe_troll_hits_you_with_giant_club", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    })
end)

ccb.runtime.handler("mon_when_xe_troll_attacks_troll_smash_without_weapon_is_disarmed", function(payload)
    return not transition.test_eoc("is_disarmed", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
    })
end)

ccb.runtime.handler("mon_when_march_lord_summer_attacks_xe_punishing_summer_heat", function(payload)
    local attacker = payload and payload.attacker or nil
    local target = payload and payload.target or nil
    local season = services.time_snapshot().season_id
    if season ~= "winter" then
        return true
    end
    local a_snap = core.char_snap(attacker)
    local t_snap = core.char_snap(target)
    return (a_snap and a_snap.creature and a_snap.creature.outside == true)
        and (t_snap and t_snap.creature and t_snap.creature.outside == true)
end)

ccb.runtime.handler("mon_when_march_lord_summer_attacks_xe_fire_in_the_blood_monster_effect", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_monster_a_fire_in_the_blood")
end)

ccb.runtime.handler("mon_when_xe_strange_event_brownie_attacks_xe_strange_brownie_open", function(payload)
    local target = payload and payload.target or nil
    local s = core.char_snap(target)
    return s ~= nil and s.avatar == true
end)

ccb.runtime.handler("mon_when_sevenoclock_passive_attacks_sevenoclock_activate", function(payload)
    return (core.time_until_named("noon", true) / 3600) >= 7
end)

ccb.runtime.handler("mon_when_sevenoclock_active_attacks_sevenoclock_pacify", function(payload)
    return (core.time_until_named("noon", false) / 3600) <= 7
end)

ccb.runtime.handler("mon_die_kreck_outcome_xe_kreck_death", function(payload)
    hooks.call("xedra:labyrinth_world.xe_kreck_death", {
        actor = payload and payload.monster or nil,
        target = payload and payload.killer or nil,
    })
end)

ccb.runtime.handler("mon_die_shoggoth_outcome_xe_shoggoth_death", function(payload)
    hooks.call("xedra:labyrinth_world.xe_shoggoth_death", {
        actor = payload and payload.monster or nil,
        target = payload and payload.killer or nil,
    })
end)

ccb.runtime.handler("mon_when_werewolf_elder_attacks_werewolf_claw_effect_effect_werewolf", function(payload)
    return not core.has_effect(payload and payload.attacker or nil, "effect_werewolf_red_handed_rage_monster")
end)

ccb.runtime.handler("mon_hit_werewolf_elder_attacks_werewolf_claw_werewolf_triggers_red", function(payload)
    hooks.call("xedra:lilin_werewolf.werewolf_triggers_red_handed_rage_chance", {
        actor = payload and payload.attacker or nil,
        target = payload and payload.target or nil,
        damage = payload and payload.total_damage or 0,
    })
end)

ccb.runtime.handler("mon_when_werewolf_elder_attacks_werewolf_claw_rage_effect_effect", function(payload)
    return core.has_effect(payload and payload.attacker or nil, "effect_werewolf_red_handed_rage_monster")
end)

ccb.runtime.handler("mon_when_werewolf_elder_attacks_werewolf_shadow_pack_extra_regeneration", function(payload)
    return core.char_hp(payload and payload.attacker or nil, "ALL", false) < 75
end)
