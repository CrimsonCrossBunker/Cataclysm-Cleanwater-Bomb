local ccb = require("ccb")
local services = ccb.services
local id = services.types.id

local function has_item(character, item)
    local gid = id("item", item)
    return gid:is_valid() and services.inventory.has_type(character, gid).value
end

local function delivery(goal, collect, items)
    ccb.runtime.handler(goal, function(context)
        return services.inventory.has_items_sum(context.speaker, items).value
    end)
    ccb.runtime.handler(collect, function(context)
        services.inventory.consume_dialogue_sum(context.character, nil, "alpha", items)
    end)
end

ccb.runtime.handler("clear_trait_has_nemesis", function(context)
    services.mutations.erase(context.character, id("mutation", "HAS_NEMESIS"))
end)

ccb.runtime.handler("deliver_angle_grinder_1_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "angle_grinder"), 1, 0)
end)

ccb.runtime.handler("deliver_hacksaw_1_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "hacksaw"), 1, 0)
end)

delivery("complete_mission_free_merchants_evac_4", "deliver_mission_free_merchants_evac_4", {
    { item = id("item", "ground_solar_panel_v2"), amount = 5 },
    { item = id("item", "ground_solar_panel"), amount = 10 },
})

delivery("complete_mission_godco_helena_1", "deliver_mission_godco_helena_1", {
    { item = id("item", "pipe_cpvc"), amount = 200 },
    { item = id("item", "pipe"), amount = 200 },
    { item = id("item", "cu_pipe"), amount = 200 },
})

delivery("complete_mission_godco_katherine_1", "deliver_mission_godco_katherine_1", {
    { item = id("item", "can_sardine"), amount = 3 },
    { item = id("item", "can_tuna"), amount = 3 },
    { item = id("item", "can_salmon"), amount = 3 },
})

delivery("complete_mission_godco_russell_trophy2", "deliver_mission_godco_russell_trophy2", {
    { item = id("item", "egg_spider_cellar"), amount = 1 },
    { item = id("item", "egg_spider_jumping"), amount = 1 },
    { item = id("item", "egg_spider_trapdoor"), amount = 1 },
    { item = id("item", "egg_spider_web"), amount = 1 },
    { item = id("item", "egg_spider_widow"), amount = 1 },
    { item = id("item", "egg_spider_wolf"), amount = 1 },
})

delivery("complete_mission_lumbermill_get_6_blankets", "deliver_mission_lumbermill_get_6_blankets", {
    { item = id("item", "blanket"), amount = 6 },
    { item = id("item", "fur_blanket"), amount = 6 },
    { item = id("item", "down_blanket"), amount = 6 },
    { item = id("item", "blanket_weighted"), amount = 6 },
    { item = id("item", "quilt"), amount = 6 },
    { item = id("item", "quilt_patchwork"), amount = 6 },
    { item = id("item", "electric_blanket"), amount = 6 },
})

delivery("complete_mission_ranch_foreman_2", "deliver_mission_ranch_foreman_2", {
    { item = id("item", "blanket"), amount = 25 },
    { item = id("item", "fur_blanket"), amount = 25 },
    { item = id("item", "down_blanket"), amount = 25 },
    { item = id("item", "blanket_weighted"), amount = 25 },
    { item = id("item", "electric_blanket"), amount = 25 },
})

delivery("complete_mission_ranch_scavenger_1", "deliver_mission_ranch_scavenger_1", {
    { item = id("item", "spear_knife"), amount = 12 },
    { item = id("item", "spear_knife_superior"), amount = 12 },
    { item = id("item", "spear_knife_proper"), amount = 12 },
})

ccb.runtime.handler("complete_mission_ranch_scrapper_tools_for_scrap", function(context)
    return has_item(context.speaker, "angle_grinder")
        and has_item(context.speaker, "hacksaw")
end)

ccb.runtime.handler("become_prof_fed", function(context)
    services.mutations.replace(context.character, id("mutation", "PROF_FED"))
end)

ccb.runtime.handler("become_seer_mark", function(context)
    services.mutations.replace(context.character, id("mutation", "seer_mark"))
end)

ccb.runtime.handler("deliver_doctor_centrifuge", function(context)
    local item = has_item(context.character, "centrifuge") and "centrifuge" or "microcentrifuge"
    services.inventory.consume_by_type(context.character, id("item", item), 1, 0)
end)

ccb.runtime.handler("wait_half_hour", function(context)
    services.activities.assign_timed(context.character, id("activity", "ACT_WAIT_NPC"),
        services.time.duration(30, "minute"))
end)

ccb.runtime.handler("deliver_book_binder_10_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "book_binder"), 10, 0)
end)

ccb.runtime.handler("deliver_paper_500_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "paper"), 500, 0)
end)

ccb.runtime.handler("deliver_anesthetic_3000_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "anesthetic"), 3000, 0)
end)

delivery("complete_mission_godco_corrie_machine1", "deliver_mission_godco_corrie_machine1", {
    { item = id("item", "ground_solar_panel"), amount = 1 },
    { item = id("item", "ground_solar_panel_v2"), amount = 1 },
    { item = id("item", "solar_panel"), amount = 4 },
    { item = id("item", "solar_panel_v2"), amount = 4 },
})

ccb.runtime.handler("deliver_gasoline_200_items", function(context)
    services.inventory.consume_by_type(context.character, id("item", "gasoline"), 200, 0)
end)

ccb.runtime.handler("prepare_60_cattail_stalks", function(context)
    local services = ccb.services
    services.inventory.consume_by_type(context.giver or context.character,
        services.types.id("item", "cattail_stalk"), 60, 0)
end)

ccb.runtime.handler("teach_cattail_jelly", function(context)
    ccb.services.recipes.learn(context.character, ccb.services.types.id("recipe", "cattail_jelly"))
end)

ccb.runtime.handler("teach_cake2", function(context)
    ccb.services.recipes.learn(context.character, ccb.services.types.id("recipe", "cake2"))
end)

local function deliver_first_item(context, items)
    local chosen = items[#items]
    for _, item in ipairs(items) do
        if has_item(context.character, item) then
            chosen = item
            break
        end
    end
    local item_id = id("item", chosen)
    if context.giver then
        local result = services.inventory.hand_in(context.character, context.giver, item_id, 1, 0)
        if result.ok then
            ccb.presentation.notice(result.value.notice)
            return
        end
    end
    services.inventory.consume_by_type(context.character, item_id, 1, 0)
end

ccb.runtime.handler("deliver_isherwood_carlos_anvil", function(context)
    deliver_first_item(context, { "anvil", "anvil_crude", "anvil_heavy", "anvil_bronze" })
end)

ccb.runtime.handler("deliver_mission_get_antibiotics", function(context)
    deliver_first_item(context, { "antibiotics", "strong_antibiotic", "panacea" })
end)

ccb.runtime.handler("deliver_mission_get_drivebelts", function(context)
    local item_name = services.inventory.has_items(context.character, id("item", "drivebelt"), 3, 0).value
        and "drivebelt" or "drivebelt_makeshift"
    if not context.giver then return end
    local result = services.inventory.transfer_by_type(context.character, context.giver, id("item", item_name), 3)
    if not result.ok then error(result.error.message) end
    ccb.presentation.notice(result.value.notice)
end)
