local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

ccb.runtime.handler("test_plant_planted", function()
    services.variables.set_global("test_planted", 1)
end, 1)

ccb.runtime.handler("test_plant_grow", function(payload)
    if payload and payload.new_stage then
        services.variables.set_global("test_grow_stage", payload.new_stage)
    end
end, 1)

ccb.runtime.handler("test_plant_mature", function()
    services.variables.set_global("test_mature", 1)
end, 1)

ccb.runtime.handler("test_plant_overgrow", function()
    services.variables.set_global("test_overgrow", 1)
end, 1)

ccb.runtime.handler("test_plant_harvest", function(payload)
    local count = (payload and payload.numbers and payload.numbers.plant_count) or 0
    services.variables.set_global("test_harvest_count", count)
end, 1)

ccb.runtime.handler("test_plant_fertilize", function(payload)
    local fert = (payload and payload.strings and payload.strings.fertilizer_id) or ""
    local red = (payload and payload.numbers and payload.numbers.reduction_turns) or 0
    services.variables.set_global("test_fertilizer", fert)
    services.variables.set_global("test_fertilize_reduction_turns", red)
end, 1)

ccb.runtime.handler("test_plant_water", function(payload)
    local added = (payload and payload.numbers and payload.numbers.water_added) or 0
    services.variables.set_global("test_water_added", added)
end, 1)

do
    local seed_hooks = content.PlantLifecycle {
        id = "test_seed_eoc",
        target = "seed",
        on_plant = "test_plant_planted",
        on_grow = "test_plant_grow",
        on_mature = "test_plant_mature",
        on_overgrow = "test_plant_overgrow",
        on_harvest = "test_plant_harvest",
        on_fertilize = "test_plant_fertilize",
        on_water = "test_plant_water",
    }
    content.add(seed_hooks)
end

do
    local furn_seed = content.PlantLifecycle {
        id = "test_f_plant_seed",
        target = "furniture",
        on_plant = "test_plant_planted",
        on_grow = "test_plant_grow",
    }
    content.add(furn_seed)
end

do
    local furn_seedling = content.PlantLifecycle {
        id = "test_f_plant_seedling",
        target = "furniture",
        on_grow = "test_plant_grow",
    }
    content.add(furn_seedling)
end

do
    local furn_mature = content.PlantLifecycle {
        id = "test_f_plant_mature",
        target = "furniture",
        on_mature = "test_plant_mature",
    }
    content.add(furn_mature)
end

do
    local furn_harvest = content.PlantLifecycle {
        id = "test_f_plant_harvest",
        target = "furniture",
        on_harvest = "test_plant_harvest",
    }
    content.add(furn_harvest)
end

do
    local furn_overgrown = content.PlantLifecycle {
        id = "test_f_plant_overgrown",
        target = "furniture",
        on_overgrow = "test_plant_overgrow",
    }
    content.add(furn_overgrown)
end

local function read_test_global(key)
    local res = services.variables.get_global(key)
    if res and res.ok and res.value and res.value.exists then
        return res.value.value
    end
    return nil
end

ccb.runtime.handler("test_climate_grow", function(payload)
    if not payload or not payload.character then
        return
    end
    local count = tonumber(read_test_global("test_climate_callbacks")) or 0
    services.variables.set_global("test_climate_callbacks", tostring(count + 1))
    local dest_x = tonumber(read_test_global("test_climate_dest_x"))
    local dest_y = tonumber(read_test_global("test_climate_dest_y"))
    if dest_x and dest_y and payload.position then
        services.relocation.set_position(payload.character,
            services.coords.tripoint_abs_ms(dest_x, dest_y, payload.position.z))
    end
    if read_test_global("test_climate_replace") == "1" then
        local act_id = services.types.id("activity", "ACT_ADD_VARIABLE_COMPLETE")
        local res = services.activities.assign_timed(
            payload.character, act_id, services.time.duration_from_turns(3))
        assert(res and res.ok, "expected timed replacement activity assignment to succeed")
    end
end, 1)

do
    local climate_seed_hooks = content.PlantLifecycle {
        id = "test_seed_climate",
        target = "seed",
        on_grow = "test_climate_grow",
    }
    content.add(climate_seed_hooks)
end
