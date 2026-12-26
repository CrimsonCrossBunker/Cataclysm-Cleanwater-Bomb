--- Cybernetics definitions and bionic lifecycle hooks for Aftershock: Exoplanet.
local ccb = require("ccb")
local hooks = require("ccb_hooks")

local SHIELD_PROFILES = {
    bio_shield_weak = {
        hook_id = "aftershock_exoplanet:cybernetics.bio_shield_weak_activate",
        shield_max_hp = 120,
        shield_regen = 1,
        shield_regen_rate = 2,
        success_message = "The shield activates.",
        failure_message = "Your implant vibrates uncomfortably as the shield fails to activate.",
    },
    bio_shield_medium = {
        hook_id = "aftershock_exoplanet:cybernetics.bio_shield_medium_activate",
        shield_max_hp = 550,
        shield_regen = 2,
        shield_regen_rate = 1,
        success_message = "The shield activates.",
        failure_message = "Your implant vibrates uncomfortably as the shield fails to activate.",
    },
    bio_shield_heavy = {
        hook_id = "aftershock_exoplanet:cybernetics.bio_shield_heavy_activate",
        shield_max_hp = 10000,
        shield_regen = 20,
        shield_regen_rate = 1,
        success_message = "All surrounding noise is muted as the barrier coalesces.",
        failure_message = "Your implant vibrates uncomfortably as the shield fails to activate.",
    },
}

for _, spec in pairs(SHIELD_PROFILES) do
    hooks.define {
        id = spec.hook_id,
        kind = "action",
        params = {
            actor = "creature?",
        },
        run = function(p)
            return hooks.call("aftershock_exoplanet:cybernetics_hacking.bio_start_shield", {
                actor = p.actor,
                shield_max_hp = spec.shield_max_hp,
                shield_regen = spec.shield_regen,
                shield_regen_rate = spec.shield_regen_rate,
                success_message = spec.success_message,
                failure_message = spec.failure_message,
            })
        end,
    }
end

ccb.content.add(ccb.content.Bionic {
    id = "afs_bio_chemical_enhancement_rig",
    name = ccb.content.text("Chemical Enhancement Rig and computer"),
    description = ccb.content.text("An implanted AI module and medication dispenser calculates the optimal chemical mix to keep you on your toes and ready for combat.  This bionic must be active to function and while it functions your body is at a heightened performance but if it turns off it will take you several days to get back to normal.  There are a significant number of baseline bonuses granted by this setup but people around will notice your junkie behavior.  This bionic must be active to function."),
    activation_energy_millijoules = 100000,
    over_time_energy_millijoules = 20000,
    charge_time_turns = 60,
    occupied_bodyparts = {
        { bodypart = "head", slots = 5 },
        { bodypart = "torso", slots = 10 },
        { bodypart = "arm_l", slots = 3 },
        { bodypart = "arm_r", slots = 3 },
        { bodypart = "leg_l", slots = 3 },
        { bodypart = "leg_r", slots = 3 },
    },
    flags = { "BIONIC_TOGGLED" },
    enchantments = { "heightened_performance" },
    included_bionics = { "afs_speed_injection", "afs_healing_injection", "afs_strength_injection" },
    activated_on_install = true,
})
ccb.content.add(ccb.content.Bionic {
    id = "afs_speed_injection",
    name = ccb.content.text("Speed Injection System"),
    description = ccb.content.text("The chemical injection system and microcomputer that when activated greatly enhances your reaction times and overall speed.  Upon deactivation, the user may experience dizziness, heart palpitations and ravenous appetites."),
    activation_energy_millijoules = 100000,
    over_time_energy_millijoules = 20000,
    charge_time_turns = 60,
    flags = { "BIONIC_TOGGLED" },
    enchantments = { "BIONIC_ENCH_afs_speed_injection_0" },
})
ccb.content.add(ccb.content.Bionic {
    id = "afs_healing_injection",
    name = ccb.content.text("Pain Suppression Injection System"),
    description = ccb.content.text("The chemical injection system and microcomputer that when activated gives a burst of chemicals that allows your blood to work a little harder at stabilizing the body and then flushes your system with a powerful anesthetic that allows you to continue operating at high capacity.  Upon deactivation, the user may experience extreme lethargy, sudden loss of consciousness, among other symptoms that may prove potentially fatal if not in a safe location."),
    activation_energy_millijoules = 100000,
    over_time_energy_millijoules = 20000,
    charge_time_turns = 60,
    flags = { "BIONIC_TOGGLED" },
    active_flags = { "POWERED_THERMAL_PAIN_RELIEF" },
    enchantments = { "BIONIC_ENCH_afs_healing_injection_0" },
})
ccb.content.add(ccb.content.Bionic {
    id = "afs_strength_injection",
    name = ccb.content.text("Strength Injection System"),
    description = ccb.content.text("The chemical injection system and microcomputer that, when activated, provides a steroid burst, significantly enhancing strength and stamina while accelerating metabolism.  Upon deactivation, the user may experience sleepiness and feel worn down."),
    activation_energy_millijoules = 100000,
    over_time_energy_millijoules = 20000,
    charge_time_turns = 60,
    flags = { "BIONIC_TOGGLED" },
    enchantments = { "BIONIC_ENCH_afs_strength_injection_0" },
})
ccb.content.add(ccb.content.Bionic {
    id = "bio_shield_weak",
    name = ccb.content.text("HawkingCorps Mark I Shield"),
    description = ccb.content.text("Imagine a computer inside your body playing pong against the universe.  The paddles are made of -color glass condensate- and any and all of their specific functions are the intellectual property of the Hawking Corporation and/or its local subsidiaries.\n-From the owners manual of HawkingCorps Mark I Shield.\n\nActivating the shield will create an energy shield capable of negating a modest amount of damage from weak or improvised weapons."),
    activation_energy_millijoules = 10000000,
    over_time_energy_millijoules = 1000000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 8 },
    },
    flags = { "BIONIC_TOGGLED" },
    active_flags = { "BIO_SHIELD_ACTIVE" },
    available_upgrades = { "bio_shield_medium", "bio_shield_heavy" },
})
ccb.content.add(ccb.content.Bionic {
    id = "bio_shield_medium",
    name = ccb.content.text("HawkingCorps Mark V Shield"),
    description = ccb.content.text("Powerful and covert, the Mark V Shield is a military-grade shielding system developed for use within UICA's special service branches.  Although much more effective than anything that could be conceived with current technology, it remains a pale imitation of the Hyperspace Age systems it was reverse-engineered from.\n\nActivating the shield will create an energy barrier capable of withstanding a modest amount of melee and ranged damage."),
    activation_energy_millijoules = 10000000,
    over_time_energy_millijoules = 2000000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 12 },
    },
    flags = { "BIONIC_TOGGLED" },
    active_flags = { "BIO_SHIELD_ACTIVE" },
    upgraded_bionic = "bio_shield_weak",
    available_upgrades = { "bio_shield_heavy" },
})
ccb.content.add(ccb.content.Bionic {
    id = "bio_shield_heavy",
    name = ccb.content.text("Kinetic Annulment System"),
    description = ccb.content.text("A powerful shielding system salvaged from a pre-Discontinuity robotic warframe, crudely adapted for compatibility with biological hosts.  Powerful enough to withstand prolonged assault from anti-vehicle weaponry."),
    activation_energy_millijoules = 1500000000,
    over_time_energy_millijoules = 100000000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 14 },
    },
    flags = { "BIONIC_TOGGLED" },
    active_flags = { "BIO_SHIELD_ACTIVE" },
    enchantments = { "BIONIC_ENCH_bio_shield_heavy_0" },
    upgraded_bionic = "bio_shield_medium",
})
ccb.content.add(ccb.content.Bionic {
    id = "afs_bio_blade_fire",
    name = ccb.content.text("Bioweapon Thermal Conduits"),
    description = ccb.content.text("An improved ulnar sheath equipped with thermal inductors allows for the super heating of all types of implanted bladed weaponry.  While this bionic is active, any deployed bionic blades will deal additional fire damage to targets."),
    activation_energy_millijoules = 1500000,
    over_time_energy_millijoules = 250000,
    occupied_bodyparts = {
        { bodypart = "arm_r", slots = 7 },
    },
    encumbrance = {
        { bodypart = "arm_r", amount = 2 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_NPC_USABLE" },
    enchantments = { "BIONIC_ENCH_afs_bio_blade_fire_0" },
})
ccb.content.add(ccb.content.Bionic {
    id = "afs_bio_blade_electric",
    name = ccb.content.text("Bioweapon Superconductive Channels"),
    description = ccb.content.text("Paired capacitor banks maintain implanted bladed weaponry under constant electrical charge.  While this bionic is active, any deployed bionic blades will deal additional electric damage with a chance of the damage arcing to other nearby targets."),
    activation_energy_millijoules = 1500000,
    over_time_energy_millijoules = 1000000,
    occupied_bodyparts = {
        { bodypart = "arm_r", slots = 7 },
    },
    encumbrance = {
        { bodypart = "arm_r", amount = 2 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_NPC_USABLE" },
    enchantments = { "BIONIC_ENCH_afs_bio_blade_electric_0" },
})

local BIONIC_ACTIVATE_HOOKS = {
    afs_bio_chemical_enhancement_rig = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chembaseline",
    afs_speed_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemspeed",
    afs_healing_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing",
    afs_strength_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemstrength",
    bio_shield_weak = "aftershock_exoplanet:cybernetics.bio_shield_weak_activate",
    bio_shield_medium = "aftershock_exoplanet:cybernetics.bio_shield_medium_activate",
    bio_shield_heavy = "aftershock_exoplanet:cybernetics.bio_shield_heavy_activate",
    afs_bio_blade_fire = "aftershock_exoplanet:cybernetics_hacking.bio_superheater_on",
    afs_bio_blade_electric = "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_on",
}

local BIONIC_DEACTIVATE_HOOKS = {
    afs_bio_chemical_enhancement_rig = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_baseline",
    afs_speed_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_speed",
    afs_healing_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_healing",
    afs_strength_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_strength",
    bio_shield_weak = "aftershock_exoplanet:cybernetics_hacking.bio_stop_shield",
    bio_shield_medium = "aftershock_exoplanet:cybernetics_hacking.bio_stop_shield",
    bio_shield_heavy = "aftershock_exoplanet:cybernetics_hacking.bio_stop_shield",
    afs_bio_blade_fire = "aftershock_exoplanet:cybernetics_hacking.bio_superheater_off",
    afs_bio_blade_electric = "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_off",
}

local BIONIC_PROCESS_HOOKS = {
    afs_healing_injection = "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing_pkill",
    bio_shield_weak = "aftershock_exoplanet:cybernetics_hacking.bio_update_ui",
    bio_shield_medium = "aftershock_exoplanet:cybernetics_hacking.bio_update_ui",
    bio_shield_heavy = "aftershock_exoplanet:cybernetics_hacking.bio_update_ui",
}

local function dispatch_bionic_hook(table_map, payload)
    local bid = payload and payload.bionic and payload.bionic.value
    if not bid then
        return
    end
    local hook_id = table_map[bid]
    if hook_id then
        hooks.call(hook_id, { actor = payload.character })
    end
end

ccb.runtime.handler("w16b_aftershock_exoplanet_on_bionic_activated", function(payload)
    dispatch_bionic_hook(BIONIC_ACTIVATE_HOOKS, payload)
end)
ccb.runtime.hook("on_bionic_activated", "w16b_aftershock_exoplanet_on_bionic_activated")

ccb.runtime.handler("w16b_aftershock_exoplanet_on_bionic_deactivated", function(payload)
    dispatch_bionic_hook(BIONIC_DEACTIVATE_HOOKS, payload)
end)
ccb.runtime.hook("on_bionic_deactivated", "w16b_aftershock_exoplanet_on_bionic_deactivated")

ccb.runtime.handler("w16b_aftershock_exoplanet_on_bionic_processed", function(payload)
    dispatch_bionic_hook(BIONIC_PROCESS_HOOKS, payload)
end)
ccb.runtime.hook("on_bionic_processed", "w16b_aftershock_exoplanet_on_bionic_processed")
