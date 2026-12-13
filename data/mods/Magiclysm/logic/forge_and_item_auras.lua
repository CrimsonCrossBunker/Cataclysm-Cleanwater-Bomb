-- Magiclysm Forge of Wonders travel and equipped item aura hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local FORGE_OM_LOCATIONS = {}
for z = 0, 4 do
    for y = 0, 3 do
        for x = 0, 3 do
            FORGE_OM_LOCATIONS[#FORGE_OM_LOCATIONS + 1] = string.format("forge_x%dy%dz%d", x, y, z)
        end
    end
end

local function is_in_forge(actor)
    for _, loc_id in ipairs(FORGE_OM_LOCATIONS) do
        if MH.char_at_om_location(actor, loc_id) then
            return true
        end
    end
    return false
end

local function can_recite_scroll(actor)
    local s = MH.char_snap(actor)
    local can_see = s and s.senses and s.senses.can_see ~= false
    return can_see == true and not MH.has_trait(actor, "MUTE") and not MH.has_trait(actor, "ILLITERATE")
end

local function define_iron_allergy_pair(hook_prefix, effect_id)
    local res_false = hook_prefix .. "_false"
    local res_true = hook_prefix .. "_true"
    hooks.define({
        id = res_false,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            MH.remove_effect(p.actor, effect_id)
            return true
        end,
    })
    hooks.define({
        id = res_true,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            MH.add_effect(p.actor, effect_id, -1)
            return true
        end,
    })
end

hooks.define({
    id = "magiclysm:conjuration_items.forge_lockdown",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    when = function(p)
        return not MH.has_trait(p.actor, "VAULT_DEFENDER")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "VAULT_DEFENDER") then
            return false
        end
        MH.grant_mutation(p.actor, "MARK_FOR_DEATH_VALZAIN")
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.validate_forge",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if MH.global_exists("loc_forge_of_wonders") then
            return true
        end
        ccb.presentation.notice(services.translate("MANUALLY FINDING THE FORGE AS A FALLBACK (PRESS SPACE)."))
        local gate_gid = MH.safe_id("furniture", "f_magiclysm_greater_translocator_gate")
        local pos = MH.find_location(
            p.actor,
            { terrain = "forge_x2y2z1" },
            { z = 0 },
            gate_gid and { kind = "furniture", id = gate_gid } or nil,
            { target_max_radius = 26 }
        )
        if pos then
            MH.set_global("loc_forge_of_wonders", pos)
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.forge_return_teleport",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if can_recite_scroll(p.actor) then
            MH.teleport(p.actor, MH.var_tripoint(p.actor, "forge_return_point"))
            MH.consume_item(p.actor, "forge_return_warp_scroll", 1, 0)
            services.messages.add(
                services.translate("As you recite the incantation the scroll burns away in your hands.  And in the blink of an eye you are suddenly somewhere else."),
                "good"
            )
            return true
        end
        services.messages.add(
            services.translate("You need to be able to see, read, and speak to recite the incantation."),
            "neutral"
        )
        return false
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.forge_teleport",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if can_recite_scroll(p.actor) then
            hooks.call("magiclysm:conjuration_items.validate_forge", { actor = p.actor })
            MH.consume_item(p.actor, "forge_warp_scroll", 1, 0)
            MH.spawn_item(p.actor, "forge_return_warp_scroll", 1)
            local ret = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
            if ret then
                MH.set_var(p.actor, "forge_return_point", ret)
            end
            MH.teleport(p.actor, MH.global_tripoint("loc_forge_of_wonders"))
            services.messages.add(
                services.translate("As you recite the incantation the runes on the scroll begin to shift.  And in the blink of an eye you are suddenly somewhere else."),
                "good"
            )
            return true
        end
        services.messages.add(
            services.translate("You need to be able to see, read, and speak to recite the incantation."),
            "neutral"
        )
        return false
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.player_in_forge",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return is_in_forge(p.actor)
    end,
    run = function(p)
        if not is_in_forge(p.actor) then
            return false
        end
        MH.add_effect(p.actor, "safe_shoppers", 3600, nil, 1)
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.forge_game_load",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        hooks.call("magiclysm:conjuration_items.player_in_forge", { actor = p.actor })
    end,
})

define_iron_allergy_pair("magiclysm:conjuration_items.iron_allergy_wearing_iron_result", "effect_iron_allergy_wearing_iron")

define_iron_allergy_pair("magiclysm:conjuration_items.iron_allergy_wearing_steel_result", "effect_iron_allergy_wearing_steel")

hooks.define({
    id = "magiclysm:conjuration_items.iron_allergy_wearing_iron_followup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local has_any = (#MH.worn_items(p.actor) > 0) or (#MH.wielded_items(p.actor) > 0)
        if has_any then
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_iron_result_true", { actor = p.actor })
        else
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_iron_result_false", { actor = p.actor })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.iron_allergy_wearing_steel_followup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local has_any = (#MH.worn_items(p.actor) > 0) or (#MH.wielded_items(p.actor) > 0)
        if has_any then
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_steel_result_true", { actor = p.actor })
        else
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_steel_result_false", { actor = p.actor })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.iron_allergy_unwearing_iron_or_steel",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "IRON_ALLERGY")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "IRON_ALLERGY") then
            local opts = p.actor and { scope = "character", actor = p.actor } or nil
            hooks.schedule(1, "magiclysm:conjuration_items.iron_allergy_wearing_iron_followup", { actor = p.actor }, opts)
            hooks.schedule(1, "magiclysm:conjuration_items.iron_allergy_wearing_steel_followup", { actor = p.actor }, opts)
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.iron_allergy_wearing_iron_or_steel",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "IRON_ALLERGY")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "IRON_ALLERGY") then
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_iron_followup", { actor = p.actor })
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_steel_followup", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.iron_allergy_wielding_iron_or_steel",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "IRON_ALLERGY")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "IRON_ALLERGY") then
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_iron_followup", { actor = p.actor })
            hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_steel_followup", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.loves_shiny_objects_followup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.set_var(p.actor, "shiny_count", 0)
        MH.remove_morale(p.actor, "morale_need_shiny_objects")
        for _, _ in ipairs(MH.worn_items(p.actor)) do
            hooks.call("magiclysm:encounters_perks.loves_shiny_objects_followup_true", { actor = p.actor })
        end
        local cnt = MH.var_num(p.actor, "shiny_count")
        services.messages.add(
            MH.expand_template("You have <u_val:shiny_count> shiny objects.", { ["<u_val:shiny_count>"] = cnt }),
            "debug"
        )
        if cnt < 6 then
            local penalty = math.floor(-30 + (cnt * 5))
            MH.add_morale(p.actor, "morale_need_shiny_objects", penalty, penalty, 604800, 1800)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.loves_shiny_objects_unwearing",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS") then
            hooks.schedule(1, "magiclysm:conjuration_items.loves_shiny_objects_followup", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.loves_shiny_objects_wearing",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS") then
            hooks.call("magiclysm:conjuration_items.loves_shiny_objects_followup", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.loves_shiny_objects_wielding",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "LOVES_SHINY_OBJECTS") then
            hooks.call("magiclysm:conjuration_items.loves_shiny_objects_followup", { actor = p.actor })
        end
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_false",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.remove_effect(p.actor, "effect_mring_sustenance")
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_true",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local opts = p.actor and { scope = "character", actor = p.actor } or nil
        if MH.effect_intensity(p.actor, "effect_mring_sustenance") >= 25 then
            local snap = MH.char_snap(p.actor)
            local kcal_pct = (snap and snap.needs and snap.needs.kcal_percent) or 0
            if kcal_pct <= 60 then
                MH.adjust_calories(p.actor, 5, "+=", false)
            end
            if kcal_pct <= 94.4 then
                MH.adjust_calories(p.actor, 7, "+=", false)
            end
            hooks.schedule(60, "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up", { actor = p.actor }, opts)
            return true
        end
        hooks.schedule(60, "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up", { actor = p.actor }, opts)
        return false
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if MH.is_wearing(p.actor, "mring_sustenance") then
            hooks.call("magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_true", { actor = p.actor })
        else
            hooks.call("magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_false", { actor = p.actor })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:conjuration_items.wearing_ring_of_sustenance",
    kind = "action",
    params = { actor = "character?", itype = "string?" },
    when = function(p)
        return p.itype == "mring_sustenance"
    end,
    run = function(p)
        if p.itype == "mring_sustenance" then
            MH.add_effect(p.actor, "effect_mring_sustenance", -1)
            hooks.schedule(60, "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
        end
    end,
})
