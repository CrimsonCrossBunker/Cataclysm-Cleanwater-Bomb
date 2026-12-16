local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id

hooks.define {
    id = "dda:food_side_effects.eat_butter",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        local count = services.characters.consumption_count(character, id("item", "butter"),
            services.time.duration(6, "hour"))
        if not count.ok then error(count.error.message) end
        if count.value < 3 then return end

        local nausea = services.effects.add(character, id("effect", "nausea"),
            services.time.duration(10, "minute"))
        if not nausea.ok and nausea.error.code ~= "rejected" then error(nausea.error.message) end
        if character.subtype == "avatar" then
            services.messages.add(ccb.services.translate("Ugh, you've been eating too much butter…"), "bad")
        end
    end,
}

ccb.runtime.handler("eat_butter", function(context)
    hooks.call("dda:food_side_effects.eat_butter", { actor = context.character })
end)

hooks.define {
    id = "dda:food_side_effects.alien_berries_poisoning_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if character.subtype == "avatar" then
            services.messages.add(ccb.services.translate("Your stomach is seized with cramps!"), "bad")
        end
        local duration = services.time.duration_from_turns(3600 + services.random.native_int(0, 16200))
        local poison = services.effects.add(character, id("effect", "alienfoodpoison"), duration)
        if not poison.ok and poison.error.code ~= "rejected" then error(poison.error.message) end
    end,
}

hooks.define {
    id = "dda:food_side_effects.eat_alien_meadow_berries",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.schedule(services.random.native_int(5 * 60, 20 * 60),
            "dda:food_side_effects.alien_berries_poisoning_due", { actor = p.actor })
    end,
}

ccb.runtime.handler("eat_alien_meadow_berries", function(context)
    hooks.call("dda:food_side_effects.eat_alien_meadow_berries", { actor = context.character })
end)
