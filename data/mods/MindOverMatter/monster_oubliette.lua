local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

hooks.define {
    id = "mom:monster_oubliette.travel",
    kind = "action",
    params = { actor = "character", dimension = "string" },
    run = function(p)
        local character = p.actor
        local dimension = p.dimension
        local result = checked(services.relocation.travel_to_dimension(dimension,
            { npc_travel_radius = 0, npc_travel_filter = "none", item_travel_radius = -1 }))
        if character.subtype == "avatar" then
            local success = dimension == "default"
                and "Your surroundings warp and fold into the recesses of the world you know."
                or "Your surroundings warp and fold before reforming into a strange landscape."
            local failure = dimension == "default" and "Nothing seems to change."
                or "You experience brief vertigo, but nothing dangerous seems to happen."
            services.messages.add(services.translate(result.accepted and success or failure), "neutral")
        end
    end,
}

hooks.define {
    id = "mom:monster_oubliette.return_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.call("mom:monster_oubliette.travel", { actor = p.actor, dimension = "default" })
    end,
}

hooks.define {
    id = "mom:monster_oubliette.highlands_return_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.call("dda:dimension_travel.highlands_return", { actor = p.actor }, { optional = true })
    end,
}

ccb.runtime.handler("mom_oubliette_return_due", function(payload)
    hooks.call("mom:monster_oubliette.return_due", { actor = payload.character })
end)

ccb.runtime.handler("mom_oubliette_highlands_return_due", function(payload)
    hooks.call("mom:monster_oubliette.highlands_return_due", { actor = payload.character })
end)

hooks.define {
    id = "mom:monster_oubliette.banish_avatar",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        local duration = 3600 + services.random.native_int(0, 259200)
        local roll = services.random.native_int(0, 8)
        local dimension
        if roll >= 7 then
            -- Native switch uses the last matching lower bound; its second case 7 replaces Mycus.
            dimension = "mom_shoggothed_world"
        elseif roll >= 6 then
            dimension = "highlands"
        elseif roll >= 4 then
            dimension = "mom_innawood_rainy"
        else
            dimension = "mom_innawood"
        end
        hooks.call("mom:monster_oubliette.travel", { actor = character, dimension = dimension })
        local return_hook = dimension == "highlands"
            and "mom:monster_oubliette.highlands_return_due"
            or "mom:monster_oubliette.return_due"
        hooks.schedule(duration, return_hook, {}, { scope = "character", actor = character })
    end,
}

hooks.define {
    id = "mom:monster_oubliette.monster_impact",
    kind = "action",
    params = { target = "creature?" },
    run = function(p)
        local target = p.target
        if not target then return end
        local character = target.subtype == "avatar" or target.subtype == "npc" or target.subtype == "character"
        local blocked = checked(services.creatures.has_flag_text(target, "TELESTOP"))
            or checked(services.creatures.has_flag_text(target, "TELEPORT_IMMUNE"))
            or checked(services.creatures.has_flag_text(target, "TELEPORT_LOCK"))
            or (character and checked(services.inventory.has_worn_flag(target, id("json_flag", "DIMENSIONAL_ANCHOR"))))
        if blocked then
            if target.subtype == "avatar" then
                services.messages.add(services.translate("You feel a strange, inward force."), "neutral")
            end
            return
        end
        local damage = 50 + services.random.native_int(0, 100)
        local death = { remove_corpse = true, suppress_message = true }
        if character then
            local hp = 0
            for _, part in ipairs { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" } do
                hp = hp + checked(services.characters.hp(target, id("body_part", part)))
            end
            if damage >= hp / 3 then
                if target.subtype == "avatar" then
                    hooks.call("mom:monster_oubliette.banish_avatar", { actor = target })
                else
                    checked(services.characters.die(target, death))
                end
            end
        elseif target.subtype == "monster" and damage >= checked(services.creatures.snapshot(target)).hp then
            checked(services.monsters.die(target, death))
        end
    end,
}

ccb.runtime.handler("mom_oubliette_monster_impact", function(impact)
    hooks.call("mom:monster_oubliette.monster_impact", { target = impact.target_creature })
end)

ccb.content.add(ccb.content.Spell {
    id = "teleport_oubliette_monster",
    name = ccb.content.text("[Ψ]Oubliette Monster"),
    description = ccb.content.text("The monster sends you to another dimension, just like you could have done to it.  Turnabout is fair play."),
    message = "", teachable = false,
    valid_targets = { "hostile" },
    spell_class = "TELEPORTER", skill = "metaphysics",
    flags = { "PSIONIC", "CONCENTRATE", "SILENT", "NO_HANDS", "NO_LEGS" },
    max_level = 10,
    shape = "blast",
    min_range = 3, max_range = 3,
}:lua_impact("mom_oubliette_monster_impact"))
