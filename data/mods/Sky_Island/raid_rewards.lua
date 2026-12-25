local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local content = ccb.content
local state = require("raid_state")
local sickness = require("raid_sickness")
local id = services.types.id

hooks.define {
    id = "skyisland:raid_rewards.warp_shard_reward",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        local won = state.checked(services.variables.get_number(character, "missionswon")).value or 0
        state.checked(services.variables.set(character, "missionswon", won + 1, { include_before = false }))
        state.set("totalbonus", services.random.native_int(0, 5) + 1)
        if state.number("challenge_mode_active") == 1 then
            state.set("totalbonus", state.number("totalbonus") * state.number("challenge_mode_reward_multiplier"))
        end
        state.message(character, ccb.services.translate("You retrieved the warp shards from the statue."), "mixed")
        sickness.bonus(character)
        local count = math.tointeger(math.modf(state.number("totalbonus", 1)))
        state.checked(services.inventory.receive_item(character, id("item", "warptoken"), count))
        if services.gameplay.mods.is_loaded("innawood") then
            hooks.call("innawood:xp_progression.shard_reward", { actor = character }, { optional = true })
        end
        state.checked(services.world.transform_radius(state.position(character), 3,
            id("terrain_furniture_transform", "sky_island_shard_statue")))
        return true
    end,
}

ccb.runtime.handler("sky_warp_shard_reward", function(payload)
    return hooks.call("skyisland:raid_rewards.warp_shard_reward", { actor = payload.character })
end)

local statue_flags = { "NOCOLLIDE", "NO_PICKUP_ON_EXAMINE", "TRANSPARENT" }

for _, spec in ipairs({
    {
        id = "f_warpshardrewardstatue",
        description = ccb.content.text("A strange statue with an arm raised, holding some warp shards in it's palm."),
        on_examine = "sky_warp_shard_reward",
    },
    {
        id = "f_warpshardrewardstatue_empty",
        description = ccb.content.text("A strange statue with an arm raised, it's palm empty."),
    },
}) do
    local obelisk = content.Furniture {
        id = spec.id,
        name = ccb.content.text("Warp Shard Obelisk"),
        description = ccb.content.text(spec.description),
        color = "dark_gray", symbol = "S", looks_like = "f_statue",
        move_cost_mod = -1, required_str = -1, coverage = 0, transparent = true,
    }
    for _, flag in ipairs(statue_flags) do
        obelisk:flag(flag)
    end
    if spec.on_examine then
        obelisk:on_examine(spec.on_examine)
    end
    content.add(obelisk)
end

local transform = content.TerrainTransform { id = "sky_island_shard_statue" }
transform:furniture {
    inputs = { "f_warpshardrewardstatue" },
    results = { { "f_warpshardrewardstatue_empty", 1 } },
}
content.add(transform)
