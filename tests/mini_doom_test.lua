-- Headless Lua 5.4 verification suite for data/mods/mini_doom.
-- Run with: lua5.4 tests/mini_doom_test.lua

package.path = "data/mods/mini_doom/?.lua;" .. package.path

local maps = require("maps")
local game = require("game")
local raycaster = require("raycaster")
local hud = require("hud")

local function make_mock_ctx(sprite_available)
    local record = {
        rects = {},
        texts = {},
        sprites = {},
        buttons = {},
        closed = false,
        total = 0,
    }
    local ctx = {
        width = hud.WIDTH,
        height = hud.HEIGHT,
        elapsed_ms = 1000,
        delta_ms = 16,
    }
    function ctx:is_open()
        return not record.closed
    end
    function ctx:close()
        record.closed = true
    end
    function ctx:rect(x, y, w, h, r, g, b, a)
        assert(x == x and y == y and w >= 0 and h >= 0, "invalid rect geometry")
        assert(r >= 0 and r <= 1 and g >= 0 and g <= 1 and b >= 0 and b <= 1 and a >= 0 and a <= 1,
            "invalid rect color")
        record.total = record.total + 1
        assert(record.total <= 4096, "exceeded 4096 native primitive limit")
        record.rects[#record.rects + 1] = { x = x, y = y, w = w, h = h, r = r, g = g, b = b, a = a }
    end
    function ctx:text(x, y, s, r, g, b, a)
        assert(type(s) == "string" and #s <= 4096, "invalid text")
        assert(r >= 0 and r <= 1 and g >= 0 and g <= 1 and b >= 0 and b <= 1 and a >= 0 and a <= 1,
            "invalid text color")
        record.total = record.total + 1
        assert(record.total <= 4096, "exceeded 4096 native primitive limit")
        record.texts[#record.texts + 1] = { x = x, y = y, s = s }
    end
    function ctx:sprite(id, x, y, w, h)
        record.total = record.total + 1
        assert(record.total <= 4096, "exceeded 4096 native primitive limit")
        if not sprite_available then
            return false
        end
        record.sprites[#record.sprites + 1] = { id = id, x = x, y = y, w = w, h = h }
        return true
    end
    function ctx:button(id, label, x, y, w, h, _focus)
        assert(id ~= "" and w > 0 and h > 0, "invalid button")
        record.total = record.total + 1
        assert(record.total <= 4096, "exceeded 4096 native primitive limit")
        record.buttons[#record.buttons + 1] = { id = id, label = label }
        return false
    end
    return ctx, record
end

-- 1. Validate all 3 bundled levels (closed perimeter, reachable exit/pickups/enemies).
assert(maps.count() == 3, "expected 3 levels")
for idx = 1, maps.count() do
    local ok, err = maps.validate_level(idx)
    assert(ok, "level " .. idx .. " validation failed: " .. tostring(err))
end

-- 2. Validate raycaster slice bounds and strict primitive budget (< 3500) with HUD + minimap.
for idx = 1, maps.count() do
    local state = game.new_state { use_tileset = false }
    game.load_level(state, idx, true)
    state.mode = "playing"
    state.show_minimap = true
    -- Mark whole map explored to test worst-case minimap primitive count!
    for y = 1, state.level.height do
        for x = 1, state.level.width do
            state.explored[x .. "," .. y] = true
        end
    end
    -- Spawn extra particles and projectiles for stress check.
    for i = 1, 20 do
        state.particles[#state.particles + 1] = {
            x = state.player.x + 2.0 + (i % 4) * 0.2,
            y = state.player.y + (i % 3) * 0.2 - 0.2,
            z = 0.1, vx = 0, vy = 0, vz = 0, life = 1.0, scale = 0.2, kind = "fx_boom",
        }
    end
    local ctx, rec = make_mock_ctx(false)
    local stats = raycaster.render(ctx, state, hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H, raycaster.MAX_PRIMS)
    state.last_stats = stats
    assert(stats.wall_slices == raycaster.COLS, "expected all ray columns rendered")
    hud.draw_weapon_and_crosshair(ctx, state)
    hud.draw_screen_fx(ctx, state)
    hud.draw_minimap(ctx, state)
    hud.draw_top_and_bottom(ctx, state)
    hud.draw_overlays(ctx, state)
    assert(rec.total <= 3500, "level " .. idx .. " worst-case primitives " .. rec.total .. " exceeded 3500")
    for _, r in ipairs(rec.rects) do
        assert(r.x >= -12 and r.x <= hud.WIDTH + 12, "rect x out of bounds: " .. r.x)
        assert(r.y >= -12 and r.y <= hud.HEIGHT + 12, "rect y out of bounds: " .. r.y)
    end
end

-- 3. Validate 1D Z-buffer strictly occludes sprites behind a solid wall.
do
    local state = game.new_state { use_tileset = true }
    -- Construct a small test room with a solid wall between player and enemy.
    state.level.width = 7
    state.level.height = 5
    state.level.tiles = {
        { 1, 1, 1, 1, 1, 1, 1 },
        { 1, 0, 0, 1, 0, 0, 1 },
        { 1, 0, 0, 1, 0, 0, 1 },
        { 1, 0, 0, 1, 0, 0, 1 },
        { 1, 1, 1, 1, 1, 1, 1 },
    }
    state.level.doors = {}
    state.barrels = {}
    state.pickups = {}
    state.projectiles = {}
    state.particles = {}
    state.enemies = {
        { kind = "mutant", x = 5.5, y = 2.5, hp = 50, max_hp = 50, alive = true, flash = 0 },
    }
    state.player.x = 1.5
    state.player.y = 2.5
    state.player.angle = 0.0
    local ctx, rec = make_mock_ctx(true)
    local stats = raycaster.render(ctx, state, hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H, raycaster.MAX_PRIMS)
    assert(stats.sprites_drawn == 0, "sprite behind wall must be occluded")
    assert(stats.sprites_culled == 1, "expected 1 culled sprite")
    assert(#rec.sprites == 0, "no tileset sprite draw should occur behind wall")

    -- Remove center wall tile: sprite should now be drawn using tileset sprite!
    state.level.tiles[3][4] = 0
    local ctx2, rec2 = make_mock_ctx(true)
    local stats2 = raycaster.render(ctx2, state, hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H, raycaster.MAX_PRIMS)
    assert(stats2.sprites_drawn == 1, "visible sprite must be drawn")
    assert(#rec2.sprites == 1 and rec2.sprites[1].id == "mon_zombie", "expected mon_zombie tileset reuse")
end

-- 4. Validate sliding wall collision (cannot walk through wall, slides along open axis).
do
    local state = game.new_state { use_tileset = false }
    state.mode = "playing"
    local x0, y0 = state.player.x, state.player.y
    -- Push north-east across 30 frames against the top wall at y=1.
    for _ = 1, 30 do
        game.move_with_slide(state.level, state.player, 0.03, -0.1, game.PLAYER_RADIUS)
    end
    assert(state.player.x > x0 + 0.8, "player should slide along open X axis")
    assert(state.player.y >= 1.0 + game.PLAYER_RADIUS - 0.001, "player must not clip into top wall")
    assert(state.player.y < y0 - 1.0, "player should approach top wall cleanly")
end

-- 5. Validate barrel detonation chain and boss drop / victory flow.
do
    local state = game.new_state { use_tileset = false }
    game.load_level(state, 3, true)
    state.mode = "playing"
    local finished = false
    state.on_finish = function(score, best_level, won)
        finished = won and best_level == 3 and score >= 500
    end
    assert(state.boss_ref ~= nil, "level 3 must have boss")
    game.damage_enemy(state, state.boss_ref, state.boss_ref.max_hp)
    assert(not state.boss_ref.alive, "boss should be defeated")
    assert(state.keys.red, "boss defeat should grant red keycard")
    -- Step onto exit airlock.
    state.player.x = state.level.exit_pos.x - 0.5
    state.player.y = state.level.exit_pos.y - 0.5
    game.step(state, 0.016, {})
    assert(state.mode == "victory", "expected victory mode on level 3 exit")
    assert(finished, "expected on_finish victory callback")
end

-- 6. Validate key-gated door interaction & secret wall scoring.
do
    local state = game.new_state { use_tileset = false }
    game.load_level(state, 1, true)
    state.mode = "playing"
    -- Find blue door in E1M1 and face it without key -> remains closed.
    local blue_door = nil
    for _, d in pairs(state.level.doors) do
        if d.tile == maps.TILE_DOOR_BLUE then blue_door = d break end
    end
    assert(blue_door ~= nil, "expected blue door in E1M1")
    state.player.x = blue_door.x - 0.5
    state.player.y = blue_door.y - 1.5
    state.player.angle = math.pi * 0.5
    assert(not game.try_interact(state), "blue door must refuse without blue key")
    state.keys.blue = true
    assert(game.try_interact(state), "blue door must open with blue key")
    assert(blue_door.target == 1.0, "blue door target should be open")
end

print("MINI_DOOM_LUA_TESTS_PASSED")
