--- Monster death, attack condition, hit, and revival runtime handlers for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local PORTAL_ACTIVE_WEATHERS = {
    portal_storm = true,
    distant_portal_storm = true,
    close_portal_storm = true,
}

local function register_death_hook_handler(handler_id, hook_id)
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = type(payload) == "table" and payload.monster or nil,
            target = type(payload) == "table" and payload.killer or nil,
        })
    end)
end

local function register_hit_hook_handler(handler_id, hook_id)
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = type(payload) == "table" and payload.attacker or nil,
            target = type(payload) == "table" and payload.target or nil,
            damage = type(payload) == "table" and payload.total_damage or 0,
        })
    end)
end

register_death_hook_handler("mon_die_secubot_balthazar_outcome_balthazar_secubot_death", "dda:exodii_robofac.balthazar_secubot_death")
register_death_hook_handler("mon_die_turret_rifle_balthazar_outcome_balthazar_turret_death", "dda:labs_dungeons.balthazar_turret_death")
register_death_hook_handler("mon_die_amigara_horror_outcome_last_amigara_death", "dda:random_encounters.last_amigara_death")
register_death_hook_handler("mon_die_void_spider_outcome_hurt_weaver", "dda:random_encounters.hurt_weaver")
register_death_hook_handler("mon_die_yugg_outcome_yugg_death", "dda:random_encounters.yugg_death")
register_death_hook_handler("mon_die_yrax_quadraphract_outcome_quadraphract_dies", "dda:bionics_mutations.quadraphract_dies")
register_death_hook_handler("mon_die_yrax_quadraphract_leg_outcome_quadraphract_hurt", "dda:bionics_mutations.quadraphract_hurt")
register_death_hook_handler("mon_die_zombie_nemesis_outcome_nemesis_died", "dda:random_encounters.nemesis_died")

ccb.runtime.handler("mon_when_feral_serum_user_armus_attacks_armus_user_armor_effect_effect", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    return not helpers.has_effect(attacker, "effect_mon_feral_serum_user_armus")
end)

ccb.runtime.handler("mon_act_feral_serum_user_armus_attacks_armus_user_armor_feral_armus", function(payload)
    hooks.call("dda:random_encounters.feral_armus_take_armus", {
        actor = type(payload) == "table" and payload.attacker or nil,
        target = type(payload) == "table" and payload.target or nil,
    })
    return true
end)

ccb.runtime.handler("mon_when_shared_attacks_star_vampire_bite_target_valid_drink", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local target = type(payload) == "table" and payload.target or nil
    return not hooks.query("dda:items_vehicles.target_valid_drink", { actor = attacker, target = target })
end)

ccb.runtime.handler("mon_when_shared_attacks_star_vampire_blood_drinking_target_valid_drink", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local target = type(payload) == "table" and payload.target or nil
    return helpers.has_flag(attacker, "GRAB_FILTER")
        and helpers.has_flag(target, "GRAB")
        and hooks.query("dda:items_vehicles.target_valid_drink", { actor = attacker, target = target })
end)

register_hit_hook_handler("mon_hit_star_vampire_attacks_star_vampire_blood_drinking_star_vampire", "dda:random_encounters.star_vampire_fanged_drink_blood")
register_hit_hook_handler("mon_hit_star_vampire_coiling_attacks_star_vampire_blood_drinking_star", "dda:random_encounters.star_vampire_coiling_drink_blood")

ccb.runtime.handler("mon_when_shared_attacks_star_vampire_blood_drinking_ferals_species", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local target = type(payload) == "table" and payload.target or nil
    local feral_id = helpers.safe_id("species", "FERAL")
    return helpers.has_flag(attacker, "GRAB_FILTER")
        and helpers.has_flag(target, "GRAB")
        and target ~= nil
        and feral_id ~= nil
        and services.creatures.has_species(target, feral_id).value == true
end)

-- Source JSON weakpoint 'sectioned_filaments' referenced a non-existent morale EOC (removed in data/json/monsters/nether.data-part-000013.data.lua).
ccb.runtime.handler("weapon_hit_wps_mon_nether_cucumber_inline_effects_filaments_morale", function()
    return true
end)

ccb.runtime.handler("mon_when_yrax_sphenocorona_attacks_sphenocorona_inactive", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local cs = helpers.creature_snap(attacker)
    return not PORTAL_ACTIVE_WEATHERS[helpers.weather_id()] and (cs ~= nil and cs.outside == true)
end)

ccb.runtime.handler("mon_when_golden_monolith_attacks_sphenocorona_active", function()
    return PORTAL_ACTIVE_WEATHERS[helpers.weather_id()] == true
end)

ccb.runtime.handler("revive_zombie_revive_forms_fungal_mound_json_flag_fungus", function(payload)
    local pos = helpers.to_tripoint(type(payload) == "table" and payload.position or nil)
    return helpers.pos_terrain_has_flag(pos, "FUNGUS")
end)

for _, spec in ipairs({
    { id = "mon_when_devourer_attacks_grab_2", min_int = 100 },
    { id = "mon_when_devourer_attacks_grab_3", min_int = 250 },
    { id = "mon_when_devourer_attacks_stretch_bite", min_int = 200 },
    { id = "mon_when_devourer_attacks_smash", min_int = 300 },
}) do
    ccb.runtime.handler(spec.id, function(payload)
        local attacker = type(payload) == "table" and payload.attacker or nil
        return helpers.effect_intensity(attacker, "grown_of_fuse") > spec.min_int
    end)
end

for _, spec in ipairs({
    { id = "mon_when_devourer_attacks_bite_devourer_1", min_int = 75 },
    { id = "mon_when_devourer_attacks_bite_devourer_2", min_int = 150 },
    { id = "mon_when_devourer_attacks_bite_devourer_3", min_int = 250 },
}) do
    ccb.runtime.handler(spec.id, function(payload)
        local attacker = type(payload) == "table" and payload.attacker or nil
        local target = type(payload) == "table" and payload.target or nil
        return helpers.has_flag(attacker, "GRAB_FILTER")
            and helpers.has_flag(target, "GRAB")
            and helpers.effect_intensity(attacker, "grown_of_fuse") > spec.min_int
    end)
end

ccb.runtime.handler("mon_when_devourer_attacks_acid_charge_effect_maimed_acid_gland_body_part", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    return not helpers.has_effect(attacker, "maimed_acid_gland")
        and helpers.has_effect(attacker, "absorbed_acidic")
end)

ccb.runtime.handler("mon_when_devourer_attacks_acid_slash_effect_maimed_acid_gland_body_part", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    return not helpers.has_effect(attacker, "maimed_acid_gland")
        and not helpers.has_effect(attacker, "maimed_claws")
        and not helpers.has_effect(attacker, "maimed_arm")
        and helpers.has_effect(attacker, "absorbed_acidic")
        and helpers.has_effect(attacker, "acid_charged")
end)

ccb.runtime.handler("mon_when_devourer_attacks_devourer_spawn_raptors_effect_absorbed", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    return helpers.has_effect(attacker, "absorbed_pupating")
end)

ccb.runtime.handler("mon_hit_devourer_attacks_devourer_spawn_raptors", function(payload)
    hooks.call("dda:random_encounters.devourer_spawn_raptors", {
        actor = type(payload) == "table" and payload.attacker or nil,
        target = type(payload) == "table" and payload.target or nil,
    })
end)

ccb.runtime.handler("mon_when_devourer_daitya_attacks_bite_daitya", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local target = type(payload) == "table" and payload.target or nil
    return helpers.has_flag(attacker, "GRAB_FILTER") and helpers.has_flag(target, "GRAB")
end)

ccb.runtime.handler("mon_when_devourer_daitya_attacks_daitya_spawn_clones", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    return helpers.char_hp(attacker, "ALL", false) > 190
end)

ccb.runtime.handler("mon_hit_devourer_daitya_attacks_daitya_spawn_clones", function(payload)
    hooks.call("dda:random_encounters.daitya_spawn_clones", {
        actor = type(payload) == "table" and payload.attacker or nil,
        target = type(payload) == "table" and payload.target or nil,
    })
end)

ccb.runtime.handler("mon_when_zombie_brute_attacks_smash", function(payload)
    local attacker = type(payload) == "table" and payload.attacker or nil
    local target = type(payload) == "table" and payload.target or nil
    return helpers.has_flag(attacker, "GRAB_FILTER")
        and helpers.has_flag(target, "GRAB")
        and helpers.char_val_extra(target, "size") <= 4
end)
