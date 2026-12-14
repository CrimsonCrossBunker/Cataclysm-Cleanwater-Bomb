local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.ExplosionLight { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.ExplosionLight(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native composable explosion-light recipes
    {
        id = "default_blast",
        calls = {
            { "stop", 255, 215, 70, 150 },
            { "stop", 210, 40, 0, 70 },
            { "waves", {
                travel = 0.38,
                gap = 0.25,
                rise = 0.050000000000000003,
                fade = 0.10000000000000001,
                blend = 0.050000000000000003,
                spread_jitter = 0.070000000000000007,
                color_jitter = 0.050000000000000003,
                flicker = 0.17999999999999999,
                easing = "linear",
            } },
            { "duration", {
                base_ms = 120,
                per_tile_ms = 45,
                minimum_ms = 150,
                maximum_ms = 900,
            } },
            { "shockwave", {
                enabled = true,
                strength = 0.45000000000000001,
                speed = 1.1000000000000001,
                thickness = 1.5,
            } },
        },
    },
    {
        id = "fire_blast",
        calls = {
            { "stop", 255, 195, 50, 165 },
            { "stop", 170, 25, 0, 80 },
            { "waves", {
                travel = 0.41999999999999998,
                gap = 0.29999999999999999,
                rise = 0.050000000000000003,
                fade = 0.14000000000000001,
                blend = 0.059999999999999998,
                spread_jitter = 0.10000000000000001,
                color_jitter = 0.059999999999999998,
                flicker = 0.29999999999999999,
                easing = "linear",
            } },
            { "duration", {
                base_ms = 120,
                per_tile_ms = 45,
                minimum_ms = 150,
                maximum_ms = 900,
            } },
            { "shockwave", {
                enabled = true,
                strength = 0.59999999999999998,
                speed = 1,
                thickness = 2,
            } },
        },
    },
    {
        id = "rainbow_blast",
        calls = {
            { "stop", 255, 40, 40, 170 },
            { "stop", 255, 150, 30, 165 },
            { "stop", 255, 240, 60, 160 },
            { "stop", 60, 220, 80, 150 },
            { "stop", 50, 120, 255, 135 },
            { "stop", 90, 60, 220, 110 },
            { "stop", 180, 70, 230, 80 },
            { "waves", {
                travel = 0.32000000000000001,
                gap = 0.17999999999999999,
                rise = 0.040000000000000001,
                fade = 0.12,
                blend = 0.10000000000000001,
                spread_jitter = 0.059999999999999998,
                color_jitter = 0.029999999999999999,
                flicker = 0.12,
                easing = "smoothstep",
            } },
            { "duration", {
                base_ms = 260,
                per_tile_ms = 70,
                minimum_ms = 350,
                maximum_ms = 1600,
            } },
            { "screen_shake", 5, 320 },
            { "shockwave", {
                enabled = true,
                strength = 0.5,
                speed = 1.1499999999999999,
                thickness = 1.6000000000000001,
            } },
        },
    },
    {
        id = "muzzle_flash",
        calls = {
            { "stop", 255, 255, 235, 200 },
            { "stop", 255, 190, 70, 120 },
            { "waves", {
                travel = 0.10000000000000001,
                gap = 0.29999999999999999,
                rise = 0.059999999999999998,
                fade = 0.25,
                blend = 0.12,
                spread_jitter = 0.040000000000000001,
                color_jitter = 0.040000000000000001,
                flicker = 0.34999999999999998,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 60,
                per_tile_ms = 10,
                minimum_ms = 80,
                maximum_ms = 130,
            } },
            { "screen_shake", 2, 130 },
        },
    },
    {
        id = "impact_spark",
        calls = {
            { "stop", 255, 250, 220, 170 },
            { "stop", 160, 150, 140, 60 },
            { "waves", {
                travel = 0.10000000000000001,
                gap = 0.29999999999999999,
                rise = 0.050000000000000003,
                fade = 0.29999999999999999,
                blend = 0.10000000000000001,
                spread_jitter = 0.029999999999999999,
                color_jitter = 0.059999999999999998,
                flicker = 0.29999999999999999,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 40,
                per_tile_ms = 0,
                minimum_ms = 55,
                maximum_ms = 90,
            } },
        },
    },
    {
        id = "bullet_tracer",
        calls = {
            { "stop", 255, 240, 200, 70 },
            { "waves", {
                travel = 0.050000000000000003,
                gap = 0.40000000000000002,
                rise = 0.040000000000000001,
                fade = 0.40000000000000002,
                blend = 0.080000000000000002,
                spread_jitter = 0.02,
                color_jitter = 0,
                flicker = 0.10000000000000001,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 45,
                per_tile_ms = 4,
                minimum_ms = 55,
                maximum_ms = 110,
            } },
        },
    },
    {
        id = "beam_laser",
        calls = {
            { "stop", 255, 70, 60, 190 },
            { "stop", 200, 20, 20, 90 },
            { "waves", {
                travel = 0.050000000000000003,
                gap = 0.40000000000000002,
                rise = 0.040000000000000001,
                fade = 0.34999999999999998,
                blend = 0.10000000000000001,
                spread_jitter = 0.02,
                color_jitter = 0,
                flicker = 0.12,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 60,
                per_tile_ms = 5,
                minimum_ms = 75,
                maximum_ms = 150,
            } },
            { "shockwave", {
                enabled = true,
                strength = 0.34999999999999998,
                speed = 1.3999999999999999,
                thickness = 1.2,
            } },
        },
    },
    {
        id = "beam_plasma",
        calls = {
            { "stop", 180, 255, 220, 200 },
            { "stop", 40, 200, 150, 100 },
            { "waves", {
                travel = 0.050000000000000003,
                gap = 0.40000000000000002,
                rise = 0.040000000000000001,
                fade = 0.34999999999999998,
                blend = 0.12,
                spread_jitter = 0.02,
                color_jitter = 0,
                flicker = 0.17999999999999999,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 65,
                per_tile_ms = 5,
                minimum_ms = 80,
                maximum_ms = 160,
            } },
            { "shockwave", {
                enabled = true,
                strength = 0.45000000000000001,
                speed = 1.3999999999999999,
                thickness = 1.3999999999999999,
            } },
        },
    },
    {
        id = "beam_lightning",
        calls = {
            { "stop", 235, 245, 255, 210 },
            { "stop", 90, 140, 255, 90 },
            { "waves", {
                travel = 0.050000000000000003,
                gap = 0.40000000000000002,
                rise = 0.029999999999999999,
                fade = 0.29999999999999999,
                blend = 0.080000000000000002,
                spread_jitter = 0.029999999999999999,
                color_jitter = 0.02,
                flicker = 0.40000000000000002,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 55,
                per_tile_ms = 4,
                minimum_ms = 65,
                maximum_ms = 130,
            } },
            { "shockwave", {
                enabled = true,
                strength = 0.40000000000000002,
                speed = 1.6000000000000001,
                thickness = 1,
            } },
        },
    },
    {
        id = "emp_blast",
        calls = {
            { "stop", 220, 240, 255, 180 },
            { "stop", 90, 160, 255, 120 },
            { "stop", 140, 110, 255, 60 },
            { "waves", {
                travel = 0.34000000000000002,
                gap = 0.16,
                rise = 0.040000000000000001,
                fade = 0.12,
                blend = 0.080000000000000002,
                spread_jitter = 0.070000000000000007,
                color_jitter = 0.040000000000000001,
                flicker = 0.40000000000000002,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 180,
                per_tile_ms = 35,
                minimum_ms = 220,
                maximum_ms = 700,
            } },
            { "screen_shake", 3, 200 },
            { "shockwave", {
                enabled = true,
                strength = 0.5,
                speed = 1.5,
                thickness = 1,
            } },
        },
    },
    {
        id = "flashbang_blast",
        calls = {
            { "stop", 255, 255, 255, 235 },
            { "waves", {
                travel = 0.29999999999999999,
                gap = 0.5,
                rise = 0.029999999999999999,
                fade = 0.25,
                blend = 0.050000000000000003,
                spread_jitter = 0.050000000000000003,
                color_jitter = 0,
                flicker = 0.080000000000000002,
                easing = "ease_out",
            } },
            { "duration", {
                base_ms = 320,
                per_tile_ms = 40,
                minimum_ms = 380,
                maximum_ms = 1100,
            } },
            { "screen_shake", 6, 280 },
        },
    },
    {
        id = "gas_cloud",
        calls = {
            { "stop", 170, 220, 90, 90 },
            { "stop", 120, 170, 60, 70 },
            { "stop", 90, 130, 50, 40 },
            { "waves", {
                travel = 0.45000000000000001,
                gap = 0.29999999999999999,
                rise = 0.14999999999999999,
                fade = 0.40000000000000002,
                blend = 0.25,
                spread_jitter = 0.12,
                color_jitter = 0.050000000000000003,
                flicker = 0.059999999999999998,
                easing = "smoothstep",
            } },
            { "duration", {
                base_ms = 600,
                per_tile_ms = 90,
                minimum_ms = 800,
                maximum_ms = 2500,
            } },
        },
    },
    {
        id = "incendiary_blast",
        calls = {
            { "stop", 255, 220, 120, 180 },
            { "stop", 255, 120, 30, 150 },
            { "stop", 190, 40, 10, 110 },
            { "stop", 110, 25, 10, 60 },
            { "waves", {
                travel = 0.46000000000000002,
                gap = 0.26000000000000001,
                rise = 0.050000000000000003,
                fade = 0.20000000000000001,
                blend = 0.10000000000000001,
                spread_jitter = 0.11,
                color_jitter = 0.070000000000000007,
                flicker = 0.32000000000000001,
                easing = "smoothstep",
            } },
            { "duration", {
                base_ms = 320,
                per_tile_ms = 85,
                minimum_ms = 420,
                maximum_ms = 2000,
            } },
            { "screen_shake", 5, 360 },
            { "shockwave", {
                enabled = true,
                strength = 0.65000000000000002,
                speed = 0.94999999999999996,
                thickness = 2.2000000000000002,
            } },
        },
    },
    {
        id = "smoke_cloud",
        calls = {
            { "stop", 185, 185, 190, 90 },
            { "stop", 140, 140, 145, 78 },
            { "stop", 95, 95, 100, 45 },
            { "waves", {
                travel = 0.050000000000000003,
                gap = 0.34000000000000002,
                rise = 0.16,
                fade = 0.55000000000000004,
                blend = 0.40000000000000002,
                spread_jitter = 0.22,
                color_jitter = 0.040000000000000001,
                flicker = 0.040000000000000001,
                easing = "smoothstep",
            } },
            { "duration", {
                base_ms = 900,
                per_tile_ms = 130,
                minimum_ms = 1300,
                maximum_ms = 3500,
            } },
        },
    },
}
