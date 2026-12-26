-- Original arcade HUD, classic bottom status bar, dynamic status face,
-- tactical minimap radar, weapon viewmodel, and menus for Mini DOOM.
-- Licensed under CC-BY-SA-3.0 as part of Cataclysm: Cleanwater Bomb.

local game = require("game")
local maps = require("maps")

local hud = {}

hud.WIDTH = 960
hud.HEIGHT = 640
hud.TOP_BAR_H = 28
hud.BOTTOM_BAR_H = 128
hud.VIEW_X = 0
hud.VIEW_Y = hud.TOP_BAR_H
hud.VIEW_W = hud.WIDTH
hud.VIEW_H = hud.HEIGHT - hud.TOP_BAR_H - hud.BOTTOM_BAR_H

local function draw_panel(ctx, x, y, w, h)
    ctx:rect(x, y, w, h, 0.22, 0.23, 0.26, 1.0)
    ctx:rect(x, y, w, 2, 0.44, 0.46, 0.50, 1.0)
    ctx:rect(x, y + h - 2, w, 2, 0.08, 0.08, 0.10, 1.0)
    ctx:rect(x + 4, y + 6, w - 8, h - 12, 0.10, 0.11, 0.13, 1.0)
end

local function draw_bar(ctx, x, y, w, h, frac, r, g, b)
    local f = math.max(0, math.min(1, frac))
    ctx:rect(x, y, w, h, 0.05, 0.06, 0.08, 1.0)
    if f > 0 then
        ctx:rect(x + 1, y + 1, (w - 2) * f, h - 2, r, g, b, 1.0)
    end
end

function hud.draw_weapon_and_crosshair(ctx, state)
    local vx, vy, vw, vh = hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H
    local cx = vx + vw * 0.5
    local cy = vy + vh * 0.5

    -- Subtle retro crosshair.
    ctx:rect(cx - 10, cy - 1, 7, 2, 0.25, 1.0, 0.65, 0.82)
    ctx:rect(cx + 3, cy - 1, 7, 2, 0.25, 1.0, 0.65, 0.82)
    ctx:rect(cx - 1, cy - 10, 2, 7, 0.25, 1.0, 0.65, 0.82)
    ctx:rect(cx - 1, cy + 3, 2, 7, 0.25, 1.0, 0.65, 0.82)

    local bob_x = math.sin(state.bob_phase) * 9.0
    local bob_y = math.abs(math.cos(state.bob_phase)) * 6.0
    local recoil_y = state.weapon_recoil * 26.0
    local wx = cx + bob_x
    local wy = vy + vh + bob_y + recoil_y

    if state.muzzle_flash > 0 then
        local fr, fg, fb = 1.0, 0.82, 0.24
        if state.active_weapon == 3 then fr, fg, fb = 0.24, 0.90, 1.0 end
        ctx:rect(wx - 46, wy - 196, 92, 68, fr, fg, fb, 0.86)
        ctx:rect(wx - 24, wy - 178, 48, 36, 1.0, 1.0, 0.92, 0.96)
    end

    if state.active_weapon == 1 then
        -- Pulse Pistol
        ctx:rect(wx - 26, wy - 104, 52, 108, 0.24, 0.28, 0.34, 1.0)
        ctx:rect(wx - 18, wy - 144, 36, 48, 0.34, 0.40, 0.48, 1.0)
        ctx:rect(wx - 8, wy - 148, 16, 12, 0.16, 0.82, 1.0, 1.0)
        ctx:rect(wx - 22, wy - 86, 44, 8, 0.16, 0.72, 0.92, 1.0)
    elseif state.active_weapon == 2 then
        -- Tactical Shotgun
        ctx:rect(wx - 44, wy - 88, 88, 92, 0.24, 0.20, 0.18, 1.0)
        ctx:rect(wx - 28, wy - 156, 24, 76, 0.32, 0.34, 0.38, 1.0)
        ctx:rect(wx + 4, wy - 156, 24, 76, 0.32, 0.34, 0.38, 1.0)
        ctx:rect(wx - 34, wy - 110, 68, 22, 0.56, 0.36, 0.20, 1.0)
    else
        -- Purifier Plasma Rifle
        ctx:rect(wx - 48, wy - 96, 96, 100, 0.18, 0.24, 0.32, 1.0)
        ctx:rect(wx - 26, wy - 154, 52, 68, 0.26, 0.34, 0.46, 1.0)
        ctx:rect(wx - 16, wy - 148, 32, 22, 0.18, 0.92, 1.0, 1.0)
        ctx:rect(wx - 36, wy - 122, 10, 42, 0.12, 0.78, 0.96, 1.0)
        ctx:rect(wx + 26, wy - 122, 10, 42, 0.12, 0.78, 0.96, 1.0)
    end
end

function hud.draw_screen_fx(ctx, state)
    local vx, vy, vw, vh = hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H
    if state.hurt_flash > 0 then
        local a = math.min(0.45, state.hurt_flash * 1.1)
        ctx:rect(vx, vy, vw, vh, 0.88, 0.08, 0.08, a)
    end
    if state.pickup_flash > 0 then
        local a = math.min(0.24, state.pickup_flash * 0.9)
        ctx:rect(vx, vy, vw, vh, 0.28, 1.0, 0.55, a)
    end
    if state.boss_ref and state.boss_ref.alive and state.mode == "playing" then
        local bw = 420
        local bx = vx + (vw - bw) * 0.5
        local by = vy + 10
        ctx:rect(bx - 4, by - 4, bw + 8, 28, 0.08, 0.04, 0.06, 0.82)
        draw_bar(ctx, bx, by + 10, bw, 10, state.boss_ref.hp / state.boss_ref.max_hp, 0.98, 0.24, 0.22)
        ctx:text(bx + 122, by - 2, "PURIFIER OVERLORD", 1.0, 0.86, 0.76, 1.0)
    end
    if state.toast_timer > 0 and state.toast ~= "" and state.mode == "playing" then
        local tw = math.max(180, #state.toast * 8 + 28)
        local tx = vx + (vw - tw) * 0.5
        local ty = vy + ((state.boss_ref and state.boss_ref.alive) and 48 or 16)
        ctx:rect(tx, ty, tw, 24, 0.05, 0.07, 0.10, 0.78)
        ctx:text(tx + 14, ty + 4, state.toast, 0.96, 0.98, 0.76, 1.0)
    end
end

local function draw_status_face(ctx, state, x, y, w, h)
    ctx:rect(x, y, w, h, 0.14, 0.15, 0.18, 1.0)
    local hp_frac = state.player.hp / math.max(1, state.player.max_hp)
    local look = math.floor(math.sin(state.time * 1.4) * 3)
    if state.face_mood == "hurt" then look = 0 end

    local fx, fy = x + 16, y + 12
    local fw, fh = w - 32, h - 22
    -- Helmet + face skin tones
    ctx:rect(fx - 4, fy - 4, fw + 8, 22, 0.28, 0.34, 0.30, 1.0)
    ctx:rect(fx, fy + 6, fw, fh - 6, 0.84, 0.68, 0.54, 1.0)
    if hp_frac <= 0.45 then
        ctx:rect(fx + 6, fy + 16, 10, 14, 0.72, 0.12, 0.14, 0.85)
    end
    if hp_frac <= 0 then
        -- KO eyes
        ctx:rect(fx + 10, fy + 22, 10, 4, 0.12, 0.10, 0.10, 1.0)
        ctx:rect(fx + fw - 20, fy + 22, 10, 4, 0.12, 0.10, 0.10, 1.0)
    else
        ctx:rect(fx + 11 + look, fy + 22, 8, 8, 0.96, 0.96, 0.96, 1.0)
        ctx:rect(fx + fw - 19 + look, fy + 22, 8, 8, 0.96, 0.96, 0.96, 1.0)
        ctx:rect(fx + 14 + look, fy + 24, 4, 4, 0.12, 0.22, 0.28, 1.0)
        ctx:rect(fx + fw - 16 + look, fy + 24, 4, 4, 0.12, 0.22, 0.28, 1.0)
    end
    -- Mouth expression
    if state.face_mood == "grin" then
        ctx:rect(fx + 12, fy + 44, fw - 24, 10, 0.96, 0.96, 0.96, 1.0)
    elseif state.face_mood == "hurt" then
        ctx:rect(fx + 16, fy + 42, fw - 32, 12, 0.68, 0.12, 0.12, 1.0)
    else
        ctx:rect(fx + 16, fy + 48, fw - 32, 5, 0.34, 0.20, 0.18, 1.0)
    end
end

function hud.draw_minimap(ctx, state)
    if not state.show_minimap or state.mode ~= "playing" then return end
    local lvl = state.level
    local cell = 7
    local mx, my = 14, hud.VIEW_Y + 14
    local mw = lvl.width * cell + 8
    local mh = lvl.height * cell + 8
    ctx:rect(mx - 2, my - 2, mw + 4, mh + 4, 0.04, 0.08, 0.10, 0.82)
    for y = 1, lvl.height do
        for x = 1, lvl.width do
            if state.explored[x .. "," .. y] then
                local t = lvl.tiles[y][x]
                local px, py = mx + 4 + (x - 1) * cell, my + 4 + (y - 1) * cell
                if t == maps.TILE_FLOOR then
                    ctx:rect(px, py, cell, cell, 0.14, 0.18, 0.22, 0.72)
                elseif t == maps.TILE_EXIT then
                    ctx:rect(px, py, cell, cell, 0.22, 1.0, 0.52, 0.95)
                elseif t == maps.TILE_DOOR_BLUE then
                    ctx:rect(px, py, cell, cell, 0.24, 0.78, 1.0, 1.0)
                elseif t == maps.TILE_DOOR_YELLOW then
                    ctx:rect(px, py, cell, cell, 1.0, 0.84, 0.18, 1.0)
                elseif t == maps.TILE_DOOR_RED then
                    ctx:rect(px, py, cell, cell, 1.0, 0.24, 0.28, 1.0)
                elseif t == maps.TILE_DOOR then
                    ctx:rect(px, py, cell, cell, 0.72, 0.76, 0.84, 1.0)
                elseif t == maps.TILE_SECRET then
                    local d = lvl.doors[x .. "," .. y]
                    if d and d.discovered then
                        ctx:rect(px, py, cell, cell, 0.92, 0.42, 1.0, 1.0)
                    else
                        ctx:rect(px, py, cell, cell, 0.36, 0.46, 0.58, 0.92)
                    end
                else
                    ctx:rect(px, py, cell, cell, 0.36, 0.46, 0.58, 0.92)
                end
            end
        end
    end
    for i = 1, #state.enemies do
        local e = state.enemies[i]
        if e.alive and state.explored[(math.floor(e.x) + 1) .. "," .. (math.floor(e.y) + 1)] then
            ctx:rect(mx + 4 + e.x * cell - 2, my + 4 + e.y * cell - 2, 4, 4, 1.0, 0.22, 0.22, 1.0)
        end
    end
    for i = 1, #state.barrels do
        local b = state.barrels[i]
        if b.alive and state.explored[(math.floor(b.x) + 1) .. "," .. (math.floor(b.y) + 1)] then
            ctx:rect(mx + 4 + b.x * cell - 1.5, my + 4 + b.y * cell - 1.5, 3, 3, 1.0, 0.62, 0.14, 1.0)
        end
    end
    local ppx = mx + 4 + state.player.x * cell
    local ppy = my + 4 + state.player.y * cell
    ctx:rect(ppx - 2.5, ppy - 2.5, 5, 5, 0.28, 1.0, 0.88, 1.0)
    ctx:rect(ppx + math.cos(state.player.angle) * 5 - 1, ppy + math.sin(state.player.angle) * 5 - 1, 3, 3, 1.0, 1.0, 0.3, 1.0)
end

function hud.draw_top_and_bottom(ctx, state)
    local actions = {}
    -- Top bar.
    ctx:rect(0, 0, hud.WIDTH, hud.TOP_BAR_H, 0.09, 0.10, 0.13, 1.0)
    ctx:text(12, 6, "MINI-DOOM // " .. state.level.name, 0.86, 0.94, 0.98, 1.0)
    local prims = state.last_stats.primitives or 0
    ctx:text(586, 6, "PRIMS:" .. prims .. "/3500", 0.56, 0.86, 0.72, 1.0)
    if ctx:button("btn_map_top", state.show_minimap and "MAP ON" or "MAP", 772, 3, 76, 22, false) then
        actions.toggle_map = true
    end
    if ctx:button("btn_exit_top", "EXIT", 860, 3, 86, 22, false) then
        actions.exit = true
    end

    -- Classic bottom status bar.
    local by = hud.HEIGHT - hud.BOTTOM_BAR_H
    ctx:rect(0, by, hud.WIDTH, hud.BOTTOM_BAR_H, 0.14, 0.15, 0.18, 1.0)
    draw_panel(ctx, 8, by + 8, 148, 112)
    local w = game.WEAPONS[state.active_weapon]
    local ammo = state.ammo[w.ammo_key] or 0
    local ammo_max = (w.id == 2) and 64 or ((w.id == 3) and 120 or 180)
    ctx:text(24, by + 20, "AMMO", 0.72, 0.76, 0.84, 1.0)
    ctx:text(24, by + 44, tostring(ammo), 1.0, 0.84, 0.24, 1.0)
    ctx:text(24, by + 66, w.short, 0.42, 0.92, 1.0, 1.0)
    draw_bar(ctx, 24, by + 88, 116, 10, ammo / ammo_max, 1.0, 0.78, 0.20)

    draw_panel(ctx, 162, by + 8, 152, 112)
    local hp_frac = state.player.hp / math.max(1, state.player.max_hp)
    local hr, hg, hb = 0.24, 0.94, 0.46
    if hp_frac < 0.35 then hr, hg, hb = 1.0, 0.24, 0.22
    elseif hp_frac < 0.65 then hr, hg, hb = 1.0, 0.76, 0.18 end
    ctx:text(178, by + 20, "HEALTH", 0.72, 0.76, 0.84, 1.0)
    ctx:text(178, by + 44, tostring(state.player.hp) .. "%", hr, hg, hb, 1.0)
    draw_bar(ctx, 178, by + 80, 120, 12, hp_frac, hr, hg, hb)

    draw_panel(ctx, 320, by + 8, 96, 112)
    draw_status_face(ctx, state, 326, by + 16, 84, 96)

    draw_panel(ctx, 422, by + 8, 144, 112)
    ctx:text(438, by + 20, "ARMOR", 0.72, 0.76, 0.84, 1.0)
    ctx:text(438, by + 44, tostring(state.player.armor) .. "%", 0.28, 0.82, 1.0, 1.0)
    draw_bar(ctx, 438, by + 80, 112, 12, state.player.armor / 100, 0.24, 0.76, 1.0)

    draw_panel(ctx, 572, by + 8, 158, 112)
    ctx:text(588, by + 20, "ARMS", 0.72, 0.76, 0.84, 1.0)
    for slot = 1, 3 do
        local owned = state.weapons_owned[slot]
        local sx = 586 + (slot - 1) * 44
        local sy = by + 42
        local active = (state.active_weapon == slot)
        ctx:rect(sx, sy, 36, 26, active and 0.94 or (owned and 0.24 or 0.12), active and 0.68 or (owned and 0.30 or 0.13), active and 0.16 or (owned and 0.36 or 0.15), 1.0)
        ctx:text(sx + 13, sy + 5, tostring(slot), owned and 0.08 or 0.35, owned and 0.10 or 0.35, owned and 0.12 or 0.38, 1.0)
    end
    ctx:text(588, by + 80, "KEYS", 0.72, 0.76, 0.84, 1.0)
    local key_defs = { { "blue", 0.22, 0.78, 1.0 }, { "yellow", 1.0, 0.84, 0.18 }, { "red", 1.0, 0.24, 0.28 } }
    for i = 1, 3 do
        local kd = key_defs[i]
        local has = state.keys[kd[1]]
        local kx = 640 + (i - 1) * 26
        ctx:rect(kx, by + 78, 20, 18, has and kd[2] or 0.18, has and kd[3] or 0.18, has and kd[4] or 0.20, 1.0)
    end

    draw_panel(ctx, 736, by + 8, 216, 112)
    ctx:text(750, by + 20, "SCORE " .. state.score, 0.96, 0.92, 0.62, 1.0)
    ctx:text(750, by + 44, "KILLS " .. state.kills .. "/" .. state.total_enemies, 0.88, 0.56, 0.52, 1.0)
    ctx:text(750, by + 68, "SECR  " .. state.secrets_found .. "/" .. state.level.secrets_total, 0.56, 0.92, 0.76, 1.0)
    ctx:text(750, by + 92, "BEST  " .. state.high_score, 0.66, 0.76, 0.88, 1.0)

    -- Compact mouse/touch fallback controls along right edge while playing.
    if state.mode == "playing" then
        local tx = hud.WIDTH - 96
        local ty = hud.VIEW_Y + hud.VIEW_H - 122
        if ctx:button("btn_v_fire", "FIRE", tx, ty, 84, 26, false) then actions.fire = true end
        if ctx:button("btn_v_use", "USE", tx, ty + 30, 84, 26, false) then actions.use = true end
        if ctx:button("btn_v_left", "< TRN", tx, ty + 60, 40, 26, false) then actions.turn_left = true end
        if ctx:button("btn_v_right", "TRN >", tx + 44, ty + 60, 40, 26, false) then actions.turn_right = true end
        if ctx:button("btn_v_pause", "PAUSE", tx, ty + 90, 84, 26, false) then actions.pause = true end
    end
    return actions
end

function hud.draw_overlays(ctx, state)
    local actions = {}
    local vx, vy, vw, vh = hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H
    local cx = vx + vw * 0.5
    local cy = vy + vh * 0.5

    if state.mode == "title" then
        ctx:rect(vx, vy, vw, vh, 0.04, 0.05, 0.08, 0.58)
        ctx:rect(cx - 260, cy - 165, 520, 326, 0.08, 0.10, 0.14, 0.92)
        ctx:rect(cx - 260, cy - 165, 520, 4, 0.24, 0.90, 0.96, 1.0)
        ctx:text(cx - 170, cy - 134, "MINI-DOOM: PURIFIER PROTOCOL", 0.30, 0.96, 1.0, 1.0)
        ctx:text(cx - 154, cy - 102, "ORIGINAL PURE-LUA 2.5D RAYCASTER", 0.88, 0.92, 0.72, 1.0)
        ctx:text(cx - 196, cy - 64, "WASD/ARROWS: Move   SPACE/LMB: Fire   E/F: Use", 0.76, 0.82, 0.90, 1.0)
        ctx:text(cx - 196, cy - 40, "1-3/Q: Weapons   TAB: Radar   SHIFT: Sprint   ESC: Pause", 0.76, 0.82, 0.90, 1.0)
        ctx:text(cx - 100, cy - 6, "HIGH SCORE: " .. state.high_score, 1.0, 0.84, 0.28, 1.0)
        if ctx:button("btn_start_1", "START E1M1", cx - 180, cy + 30, 114, 40, true) then actions.start = 1 end
        if ctx:button("btn_start_2", "E1M2 LAB", cx - 56, cy + 30, 112, 40, false) then actions.start = 2 end
        if ctx:button("btn_start_3", "E1M3 BOSS", cx + 66, cy + 30, 114, 40, false) then actions.start = 3 end
        if ctx:button("btn_title_exit", "EXIT TO CATACLYSM", cx - 110, cy + 90, 220, 34, false) then actions.exit = true end
    elseif state.mode == "paused" then
        ctx:rect(vx, vy, vw, vh, 0.04, 0.05, 0.08, 0.65)
        ctx:rect(cx - 170, cy - 120, 340, 232, 0.10, 0.12, 0.16, 0.95)
        ctx:text(cx - 46, cy - 92, "PAUSED", 1.0, 0.88, 0.30, 1.0)
        if ctx:button("btn_resume", "RESUME MISSION", cx - 120, cy - 50, 240, 38, true) then actions.resume = true end
        if ctx:button("btn_restart", "RESTART SECTOR", cx - 120, cy + 2, 240, 38, false) then actions.restart = true end
        if ctx:button("btn_pause_exit", "EXIT TO CATACLYSM", cx - 120, cy + 54, 240, 38, false) then actions.exit = true end
    elseif state.mode == "level_clear" then
        ctx:rect(vx, vy, vw, vh, 0.04, 0.10, 0.08, 0.72)
        ctx:rect(cx - 210, cy - 120, 420, 236, 0.08, 0.14, 0.12, 0.95)
        ctx:text(cx - 96, cy - 92, "SECTOR CLEARED!", 0.32, 1.0, 0.62, 1.0)
        ctx:text(cx - 120, cy - 50, "KILLS: " .. state.kills .. "/" .. state.total_enemies .. "   SECRETS: " .. state.secrets_found .. "/" .. state.level.secrets_total, 0.90, 0.94, 0.96, 1.0)
        ctx:text(cx - 80, cy - 20, "SCORE: " .. state.score, 1.0, 0.84, 0.28, 1.0)
        if ctx:button("btn_next_level", "NEXT SECTOR", cx - 110, cy + 28, 220, 40, true) then actions.next_level = true end
        if ctx:button("btn_clear_exit", "EXIT TO CATACLYSM", cx - 110, cy + 76, 220, 32, false) then actions.exit = true end
    elseif state.mode == "victory" or state.mode == "gameover" then
        local win = (state.mode == "victory")
        ctx:rect(vx, vy, vw, vh, win and 0.04 or 0.12, win and 0.10 or 0.03, win and 0.08 or 0.04, 0.76)
        ctx:rect(cx - 220, cy - 126, 440, 246, 0.08, 0.10, 0.14, 0.96)
        ctx:text(cx - (win and 108 or 82), cy - 96, win and "MISSION COMPLETE!" or "SIGNAL LOST", win and 0.32 or 1.0, win and 1.0 or 0.28, win and 0.62 or 0.26, 1.0)
        ctx:text(cx - 112, cy - 54, "FINAL SCORE: " .. state.score .. "   BEST: " .. state.high_score, 1.0, 0.88, 0.36, 1.0)
        ctx:text(cx - 122, cy - 24, "KILLS: " .. state.kills .. "   TIME: " .. math.floor(state.run_time) .. "s", 0.86, 0.92, 0.96, 1.0)
        if ctx:button("btn_retry", "PLAY AGAIN", cx - 110, cy + 24, 220, 40, true) then actions.start = 1 end
        if ctx:button("btn_end_exit", "EXIT TO CATACLYSM", cx - 110, cy + 74, 220, 34, false) then actions.exit = true end
    end
    return actions
end

return hud
