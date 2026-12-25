local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local services = ccb.services

-- Bionics definitions (preserved from eoc_bionics.lua)
ccb.content.add(ccb.content.Bionic {
    id = "bio_inventor_calorie_storage",
    name = ccb.content.text("Calorie Etherealization System"),
    description = ccb.content.text("The best place to store calories is inside your own body.  Unfortunately, caloric oversaturation causes issues that impede this perfect storage.  Thanks to magnets, orbital trajectories and your own ingenuity, your calories are now close to you and will be consumed as needed without penalties.  The process is imperfect and the orbit can't be maintained without power, but nothing preserves calories this well."),
    activation_energy_millijoules = 10000000,
    over_time_energy_millijoules = 100000,
    charge_time_turns = 10,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 8 },
    },
    flags = { "BIONIC_TOGGLED", "BIONIC_SLEEP_FRIENDLY" },
})

ccb.content.add(ccb.content.Bionic {
    id = "bio_inventor_creative_fuel",
    name = ccb.content.text("Creative-Electric Converter"),
    description = ccb.content.text("Blood is fuel?  More like everything is fuel.  This device drains your very creativity to produce power for your bionics.  It's somehow simultaneously among your best and worst ideas."),
    activation_energy_millijoules = 1000,
    occupied_bodyparts = {
        { bodypart = "head", slots = 4 },
    },
    flags = { "BIONIC_FUEL_SOURCE" },
})

ccb.content.add(ccb.content.Bionic {
    id = "bio_inventor_book_burn_boost",
    name = ccb.content.text("Book Burner's Buddy"),
    description = ccb.content.text("Probably the most selfish thing you ever made, constantly burning countless pieces of written media for fleeting knowledge.  You might think it is worth the price, but the false knowledge this so-called buddy fills you with will leave little room to learn anything else, coercing you to burn books further and forevermore for a simulacrum of smarts."),
    activation_energy_millijoules = 15000000,
    occupied_bodyparts = {
        { bodypart = "torso", slots = 6 },
    },
    enchantments = {
        "BIONIC_ENCH_bio_inventor_book_burn_boost_0",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_1",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_2",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_3",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_4",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_5",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_6",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_7",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_8",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_9",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_10",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_11",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_12",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_13",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_14",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_15",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_16",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_17",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_18",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_19",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_20",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_21",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_22",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_23",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_24",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_25",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_26",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_27",
        "BIONIC_ENCH_bio_inventor_book_burn_boost_28",
    },
})

ccb.runtime.handler("w16b_xedra_evolved_on_bionic_activated", function(payload)
    local bid = payload and payload.bionic and payload.bionic.value
    if not bid then
        return
    end
    local ch = payload.character
    if bid == "bio_inventor_calorie_storage" then
        hooks.call("xedra:dreams_inventors.bio_inventor_calorie_storage_activated", { actor = ch })
    elseif bid == "bio_inventor_creative_fuel" then
        hooks.call("xedra:dreams_inventors.inventor_creative_fuel", { actor = ch })
    elseif bid == "bio_inventor_book_burn_boost" then
        hooks.call("xedra:dreams_inventors.bio_inventor_book_burn_boost_activated", { actor = ch })
    end
end)
ccb.runtime.hook("on_bionic_activated", "w16b_xedra_evolved_on_bionic_activated")

ccb.runtime.handler("w16b_xedra_evolved_on_bionic_deactivated", function(payload)
    local bid = payload and payload.bionic and payload.bionic.value
    if not bid then
        return
    end
    local ch = payload.character
    if bid == "bio_inventor_calorie_storage" then
        hooks.call("xedra:dreams_inventors.bio_inventor_calorie_storage_deactivated", { actor = ch })
    end
end)
ccb.runtime.hook("on_bionic_deactivated", "w16b_xedra_evolved_on_bionic_deactivated")

-- Item hooks and item_use handlers (preserved from eoc_items.lua)
hooks.define({
    id = "xedra:hedge_magic.item_hedge_witchlight_dismiss",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        hooks.schedule(1, "xedra:hedge_magic.item_hedge_witchlight_dismiss_actual", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "xedra:items.cqc_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if actor and target and core.creature_snap(target) then
            services.characters.attack(actor, target, "CQB_BRUTAL", nil)
        end
        return true
    end,
})

ccb.runtime.handler("item_use_winch_teleport", function(payload)
    hooks.call("xedra:teleportation.winch_teleport", {
        actor = payload and payload.character or nil,
        item = payload and payload.item or nil,
    })
    return 1
end)

ccb.runtime.handler("item_use_item_hedge_witchlight_dismiss", function(payload)
    hooks.call("xedra:hedge_magic.item_hedge_witchlight_dismiss", {
        actor = payload and payload.character or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_cqc_attack", function(payload)
    hooks.call("xedra:items.cqc_attack", {
        actor = payload and payload.character or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_xedra_damage_reversal", function(payload)
    if not payload or not payload.character or not payload.item then
        return nil
    end
    local worn_res = services.inventory.worn_items(payload.character)
    local snap = core.item_snap(payload.item)
    local tid = snap and snap.id and snap.id.value or nil
    local is_worn = false
    if worn_res and worn_res.ok and worn_res.value then
        for _, w in ipairs(worn_res.value) do
            local ws = core.item_snap(w)
            if w == payload.item or (tid and ws and ws.id and ws.id.value == tid) then
                is_worn = true
                break
            end
        end
    end
    if not is_worn then
        services.messages.add(services.translate("You must be wearing this to activate it."), "info")
        return nil
    end
    hooks.call("xedra:chronomancer.damage_reversal", {
        actor = payload.character,
    })
    return 0
end)

ccb.runtime.handler("item_use_check_to_summon_revenant", function(payload)
    hooks.call("xedra:lilin_werewolf.check_to_summon_revenant", {
        actor = payload and payload.character or nil,
        item = payload and payload.item or nil,
    })
    return 1
end)

local ITEM_ON_USE_SPECS = {
    { id = "winch_stone", handler = "item_use_winch_teleport", name = ccb.content.text("Activate"), desc = ccb.content.text("Jump.") },
    { id = "item_hedge_witchlight", handler = "item_use_item_hedge_witchlight_dismiss", name = ccb.content.text("Activate"), desc = ccb.content.text("Dismiss the witchlight") },
    { id = "inventor_fists_plus", handler = "item_use_cqc_attack", name = ccb.content.text("Activate"), desc = ccb.content.text("Activate to read the file.") },
    { id = "xedra_inventor_damage_reversal_device", handler = "item_use_xedra_damage_reversal", name = ccb.content.text("Activate"), desc = ccb.content.text("Reverse your last injury.") },
    { id = "revenant_effigy", handler = "item_use_check_to_summon_revenant", name = ccb.content.text("Activate"), desc = ccb.content.text("Complete the ritual.") },
}

for _, spec in ipairs(ITEM_ON_USE_SPECS) do
    local item = ccb.content.Item { id = spec.id, copy_from = spec.id }
    item:on_use(spec.handler, spec.name, spec.desc)
    ccb.content.replace(item)
end
