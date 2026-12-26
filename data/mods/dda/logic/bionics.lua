-- DDA bionic definitions and native bionic lifecycle dispatchers.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content

content.add(content.Bionic {
    id = "bio_adrenaline",
    name = ccb.content.text("Adrenaline Pump"),
    description = ccb.content.text("A stimulator system has been surgically implanted alongside your adrenal glands, allowing you to trigger your body's adrenaline response at the cost of some bionic power."),
    activation_energy_millijoules = 5000,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 4 },
    },
})

content.add(content.Bionic {
    id = "bio_blood_filter",
    name = ccb.content.text("Blood Filter"),
    description = ccb.content.text("A filtration system near your heart allows you to actively filter out chemical impurities, primarily drugs.  It will have limited impact on viruses.  Note that it is not a targeted filter; ALL drugs in your system will be affected."),
    activation_energy_millijoules = 600000,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 5 },
    },
})

content.add(content.Bionic {
    id = "bio_mp3",
    name = ccb.content.text("WearMan"),
    description = ccb.content.text("Surgically implanted into your skull near the eardrums are two speakers, as well as a small port behind the left earlobe.  They can pick up local radio waves and play downloaded music in concert hall quality.  It came pre-installed with \"Rubik's Mickse\"."),
    activation_energy_millijoules = 1000,
    over_time_energy_millijoules = 1000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "head", slots = 1 },
    },
    flags = { "USES_BIONIC_POWER", "BIONIC_TOGGLED" },
})

content.add(content.Bionic {
    id = "bio_ethanol",
    name = ccb.content.text("Ethanol Burner"),
    description = ccb.content.text("You burn alcohol as fuel in an extremely efficient reaction."),
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 20 },
    },
    flags = { "BIONIC_POWER_SOURCE", "BIONIC_SHOCKPROOF", "BIONIC_TOGGLED" },
    fuel_options = { "alcohol" },
    fuel_efficiency = 0.5,
    exothermic_power_gen = true,
    passive_pseudo_items = { "internal_ethanol_tank" },
})

content.add(content.Bionic {
    id = "bio_lampoil",
    name = ccb.content.text("Oil Generator"),
    description = ccb.content.text("Slowly generates bionic power out of kerosene or motor oil."),
    charge_time_turns = 5,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 20 },
    },
    flags = { "BIONIC_POWER_SOURCE", "BIONIC_SHOCKPROOF", "BIONIC_TOGGLED" },
    fuel_options = { "lamp_oil", "motor_oil" },
    fuel_efficiency = 0.35,
    exothermic_power_gen = true,
    passive_pseudo_items = { "internal_oil_tank" },
})

content.add(content.Bionic {
    id = "bio_hydraulics",
    name = ccb.content.text("Hydraulic Muscles"),
    description = ccb.content.text("While activated, your muscles will be greatly enhanced, increasing  your strength by 10, with a minimum setting to 20."),
    activation_energy_millijoules = 10000000,
    over_time_energy_millijoules = 10000000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 10 },
        { bodypart = "arm_l", slots = 8 },
        { bodypart = "arm_r", slots = 8 },
        { bodypart = "leg_l", slots = 10 },
        { bodypart = "leg_r", slots = 10 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_NPC_USABLE" },
    enchantments = { "BIONIC_ENCH_bio_hydraulics_0" },
})

content.add(content.Bionic {
    id = "bio_metabolics",
    name = ccb.content.text("Metabolic Interchange"),
    description = ccb.content.text("Your digestive system and power supply are interconnected; bionic energy is replenished by burning calories.  Can be toggled on and off at will."),
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 20 },
    },
    flags = { "BIONIC_POWER_SOURCE", "BIONIC_TOGGLED", "BIONIC_NPC_USABLE" },
    fuel_options = { "metabolism" },
    fuel_efficiency = 0.25,
})

content.add(content.Bionic {
    id = "bio_sonar",
    name = ccb.content.text("Subaquatic Navigation System"),
    description = ccb.content.text("While active, a tiny device in your inner ear periodically generates ultrasonic pulses which aid in navigation, provided you are underwater and able to hear."),
    activation_energy_millijoules = 1000,
    trigger_energy_millijoules = 5000,
    occupied_bodyparts = {
        { bodypart = "head", slots = 1 },
    },
    flags = { "BIONIC_TOGGLED" },
})

content.add(content.Bionic {
    id = "bio_time_freeze",
    name = ccb.content.text("Time Dilation"),
    description = ccb.content.text("At the cost of all stored bionic power, you may increase your body speed and reactions dramatically, essentially freezing time.  You are still delicate, however, and violent or rapid movements may damage you due to friction."),
    activation_energy_millijoules = 50000000,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 12 },
        { bodypart = "head", slots = 3 },
        { bodypart = "arm_l", slots = 3 },
        { bodypart = "arm_r", slots = 3 },
        { bodypart = "hand_l", slots = 1 },
        { bodypart = "hand_r", slots = 1 },
        { bodypart = "leg_l", slots = 4 },
        { bodypart = "leg_r", slots = 4 },
        { bodypart = "foot_l", slots = 1 },
        { bodypart = "foot_r", slots = 1 },
    },
})

content.add(content.Bionic {
    id = "bio_fuel_cell_gasoline",
    name = ccb.content.text("Gasoline Fuel Cell"),
    description = ccb.content.text("A small gasoline fuel cell fixed to your scapula.  Despite its limited energy output compared to other fuel cells, this device still produces a significant amount of heat dissipated through a heat exhaust protruding from your back.  A diffuse network of bio-plastic bladders has been meshed with your circulatory system and serves as a fuel tank."),
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 8 },
    },
    encumbrance = {
        { bodypart = "torso", amount = 5 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_POWER_SOURCE" },
    fuel_options = { "gasoline" },
    fuel_efficiency = 0.25,
    exothermic_power_gen = true,
    passive_pseudo_items = { "internal_gasoline_tank" },
})

content.add(content.Bionic {
    id = "bio_nl_dimensional_anchor",
    name = ccb.content.text("Dimensional Anchor"),
    description = ccb.content.text("Your body has been wired with advanced technology that locks you into your native dimensionality, protecting you from unwanted teleportation and some other phase altering effects."),
    activation_energy_millijoules = 50000,
    over_time_energy_millijoules = 50000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 16 },
        { bodypart = "arm_l", slots = 3 },
        { bodypart = "arm_r", slots = 3 },
        { bodypart = "leg_l", slots = 4 },
        { bodypart = "leg_r", slots = 4 },
    },
    flags = { "USES_BIONIC_POWER", "BIONIC_TOGGLED" },
})

content.add(content.Bionic {
    id = "bio_nl_hair",
    name = ccb.content.text("Artificial Hair"),
    description = ccb.content.text("Your hair follicles have been replaced with mechanical sphincters that control the extrusion and retraction of advanced nanotube hair technology.  Activate this to change the style or color of your artificial hair."),
    activation_energy_millijoules = 1000,
    occupied_bodyparts = {
        { bodypart = "head", slots = 1 },
    },
    flags = { "BIONIC_NPC_USABLE", "BIONIC_SHOCKPROOF" },
    canceled_mutations = {
        "hair_beaded",
        "hair_body_length",
        "hair_braid",
        "hair_bun",
        "hair_buzzcut",
        "hair_crewcut",
        "hair_curls",
        "hair_detective",
        "hair_extremely_long",
        "hair_fro",
        "hair_long",
        "hair_long_mohawk",
        "hair_long_over_eye",
        "hair_medium",
        "hair_messy",
        "hair_modern",
        "hair_mohawk",
        "hair_mullet",
        "hair_ponytail",
        "hair_puff",
        "hair_punk_long",
        "hair_short",
        "hair_short_no_fringe",
        "hair_short_over_eye",
        "hair_super_princess",
        "hair_twintails",
        "hair_very_long",
        "natural_hair_growth",
        "natural_beard_growth",
        "natural_hair_color_black",
        "natural_hair_color_blond",
        "natural_hair_color_brown",
        "natural_hair_color_gray",
        "natural_hair_color_red",
        "natural_hair_color_white",
    },
})

content.add(content.Bionic {
    id = "bio_nl_blood_factory",
    name = ccb.content.text("Bone Marrow Bio-Factory"),
    description = ccb.content.text("Your bone marrow is now home to several specialized nanorobots.  Activating them will increase blood cell production at the cost of stored calories and bionic energy."),
    activation_energy_millijoules = 40000,
    over_time_energy_millijoules = 40000,
    charge_time_turns = 1,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 1 },
        { bodypart = "arm_l", slots = 1 },
        { bodypart = "arm_r", slots = 1 },
        { bodypart = "leg_l", slots = 1 },
        { bodypart = "leg_r", slots = 1 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_NPC_USABLE", "BIONIC_SLEEP_FRIENDLY", "BIONIC_SHOCKPROOF" },
})

local ACTIVATE_HOOKS = {
    bio_adrenaline = "dda:bionics_mutations.bio_adrenaline",
    bio_blood_filter = "dda:bionics_mutations.bio_blood_filter",
    bio_mp3 = "dda:bionics_mutations.bionic_wearman_selector",
    bio_hydraulics = "dda:bionics_mutations.bio_hydraulics_activated",
    bio_sonar = "dda:bionics_mutations.bio_sonar_activated",
    bio_time_freeze = "dda:character_needs.time_freeze",
    bio_nl_dimensional_anchor = "dda:bionics_mutations.bio_nl_dimensional_anchor",
    bio_nl_hair = "dda:bionics_mutations.bio_nl_hair",
}

local DEACTIVATE_HOOKS = {
    bio_mp3 = "dda:bionics_mutations.bionic_wearman_removal",
    bio_hydraulics = "dda:bionics_mutations.bio_hydraulics_deactivated",
    bio_sonar = "dda:bionics_mutations.bio_sonar_deactivated",
    bio_nl_dimensional_anchor = "dda:bionics_mutations.bio_nl_dimensional_anchor_removal",
}

local PROCESS_HOOKS = {
    bio_ethanol = "dda:bionics_mutations.bio_noise_quiet_burn",
    bio_lampoil = "dda:bionics_mutations.bio_noise_quiet_burn",
    bio_metabolics = "dda:bionics_mutations.bio_noise_digestive",
    bio_fuel_cell_gasoline = "dda:bionics_mutations.bio_noise_gasoline",
    bio_nl_blood_factory = "dda:bionics_mutations.bio_nl_blood_factory",
}

local function extract_bionic_id(payload)
    if not payload then
        return nil
    end
    local b = payload.bionic
    if type(b) == "string" then
        return b
    elseif b ~= nil and b.value ~= nil then
        return b.value
    end
    return payload.bionic_id
end

ccb.runtime.handler("w16b_dda_on_bionic_activated", function(payload)
    local bid = extract_bionic_id(payload)
    local hook_id = bid and ACTIVATE_HOOKS[bid] or nil
    if not hook_id then
        return
    end
    local args = { actor = payload and payload.character or nil }
    if bid == "bio_adrenaline" or bid == "bio_time_freeze" then
        args.act_cost = (payload and payload.activation_cost_millijoules) or 0
    end
    hooks.call(hook_id, args)
end, 1)
ccb.runtime.hook("on_bionic_activated", "w16b_dda_on_bionic_activated")

ccb.runtime.handler("w16b_dda_on_bionic_deactivated", function(payload)
    local bid = extract_bionic_id(payload)
    local hook_id = bid and DEACTIVATE_HOOKS[bid] or nil
    if hook_id then
        hooks.call(hook_id, { actor = payload and payload.character or nil })
    end
end, 1)
ccb.runtime.hook("on_bionic_deactivated", "w16b_dda_on_bionic_deactivated")

ccb.runtime.handler("w16b_dda_on_bionic_processed", function(payload)
    local bid = extract_bionic_id(payload)
    local hook_id = bid and PROCESS_HOOKS[bid] or nil
    if hook_id then
        hooks.call(hook_id, { actor = payload and payload.character or nil })
    end
end, 1)
ccb.runtime.hook("on_bionic_processed", "w16b_dda_on_bionic_processed")
