-- Magiclysm monster attack predicates, on-hit, and death entrypoints.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local function has_species(creature, species_id)
    local gid = MH.safe_id("species", species_id)
    if not (creature and gid) then
        return false
    end
    local r = services.creatures.has_species(creature, gid)
    return r ~= nil and r.ok == true and r.value == true
end

local function glade_diggable_outside(attacker, target)
    return MH.is_outside(target)
        and MH.char_terrain_has_flag(attacker, "DIGGABLE")
        and MH.char_terrain_has_flag(target, "DIGGABLE")
end

local function can_cast_mon_spell(attacker, check_mute, check_maimed)
    if not attacker then
        return false
    end
    if check_mute and MH.char_has_flag(attacker, "MUTE") then
        return false
    end
    if MH.char_has_flag(attacker, "NO_SPELLCASTING") then
        return false
    end
    if check_maimed and MH.has_effect(attacker, "maimed_arm") then
        return false
    end
    return true
end

ccb.runtime.handler("mon_when_feral_radiation_mage_attacks_feral_rad_mage_magic_fissile", function(payload)
    return can_cast_mon_spell(payload and payload.attacker or nil, true, false)
end)

ccb.runtime.handler("mon_hit_feral_radiation_mage_attacks_feral_rad_mage_magic_fissile_feral", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:encounters_perks.feral_radiation_mage_magic_fissile_irradiates_you", {
        actor = p.attacker,
        target = p.target,
    })
end)

ccb.runtime.handler("mon_when_feral_radiation_mage_attacks_feral_rad_mage_wall_of_fog_effect", function(payload)
    return can_cast_mon_spell(payload and payload.attacker or nil, false, true)
end)

ccb.runtime.handler("mon_when_feral_attacks_feral_thaum_sci_spell_mirrorimage_effect_maimed", function(payload)
    return can_cast_mon_spell(payload and payload.attacker or nil, true, true)
end)

ccb.runtime.handler("mon_when_feral_technomancer_enhanced_attacks_feral_high_technomancer", function(payload)
    return can_cast_mon_spell(payload and payload.attacker or nil, false, false)
end)

ccb.runtime.handler("mon_when_feral_technomancer_enhanced_attacks_feral_technomancer_bless", function(payload)
    local atk = payload and payload.attacker or nil
    return not MH.has_effect(atk, "effect_feral_technomancer_bless")
        and can_cast_mon_spell(atk, true, true)
end)

ccb.runtime.handler("mon_when_feral_technomancer_enhanced_attacks_feral_high_technomancer_3", function(payload)
    local atk = payload and payload.attacker or nil
    return not MH.has_effect(atk, "effect_feral_technomancer_bless")
        and MH.char_val_extra(atk, "morale") <= -20
        and can_cast_mon_spell(atk, false, true)
end)

ccb.runtime.handler("mon_when_feral_technomancer_enhanced_attacks_feral_high_technomancer_2", function(payload)
    local atk = payload and payload.attacker or nil
    return not MH.has_effect(atk, "synaptic_stim")
        and can_cast_mon_spell(atk, true, false)
end)

ccb.runtime.handler("mon_die_troll_stone_outcome_rock_troll_turn_to_stone", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:encounters_perks.rock_troll_turn_to_stone", {
        actor = p.monster or p.killer,
        target = p.monster,
    })
end)

ccb.runtime.handler("mon_when_rust_monster_aggressive_attacks_rust_monster_kill_iron_golem", function(payload)
    return has_species(payload and payload.target or nil, "IRON_GOLEM")
end)

ccb.runtime.handler("mon_hit_rust_monster_aggressive_attacks_rest_monster_rusting_rust", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:encounters_perks.rust_monster_rusting", {
        actor = p.attacker,
        target = p.target,
    })
end)

ccb.runtime.handler("mon_when_keeper_of_the_glades_attacks_keeper_of_the_glades_veggrasp", function(payload)
    local p = payload or {}
    return glade_diggable_outside(p.attacker, p.target)
end)

ccb.runtime.handler("mon_when_keeper_of_the_glades_attacks_keeper_of_the_glades_zombie_rot", function(payload)
    local p = payload or {}
    return glade_diggable_outside(p.attacker, p.target)
        and not MH.char_near_om_loc(p.attacker, "road", 2)
        and has_species(p.target, "ZOMBIE")
end)

ccb.runtime.handler("mon_when_keeper_of_the_glades_attacks_keeper_of_the_glades_banish", function(payload)
    local p = payload or {}
    return glade_diggable_outside(p.attacker, p.target)
        and (has_species(p.target, "NETHER")
            or has_species(p.target, "NETHER_EMANATION")
            or has_species(p.target, "NETHER_BURROWING"))
end)

ccb.runtime.handler("mon_hit_zombie_thaumic_attacks_grab_thaumic_zombie_mana_drain", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:arcane_schools.thaumic_zombie_mana_drain", {
        actor = p.attacker,
        target = p.target,
    })
end)

ccb.runtime.handler("mon_hit_zombie_thaumic_attacks_bite_humanoid_thaumic_zombie_mana_drain", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:arcane_schools.thaumic_zombie_mana_drain_bite", {
        actor = p.attacker,
        target = p.target,
    })
end)

ccb.runtime.handler("mon_when_zombie_thaumic_attacks_thaumic_zombie_drain_hit_effect_maimed", function(payload)
    local atk = payload and payload.attacker or nil
    return not MH.char_has_flag(atk, "GRAB_FILTER")
        and not MH.has_effect(atk, "maimed_arm")
end)
