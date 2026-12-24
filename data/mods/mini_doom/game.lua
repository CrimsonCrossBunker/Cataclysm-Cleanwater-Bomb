-- Pure-Lua game state, physics, combat, AI, and level progression for Mini DOOM.
-- Licensed under CC-BY-SA-3.0 as part of Cataclysm: Cleanwater Bomb.

local maps = require("maps")

local game = {}

game.PLAYER_RADIUS = 0.28
game.WALK_SPEED = 3.2
game.SPRINT_SPEED = 4.9
game.TURN_SPEED = 2.45

game.WEAPONS = {
    { id = 1, name = "PULSE PISTOL", short = "PISTOL", ammo_key = "pistol", cost = 1, damage = 24, cooldown = 0.22, pellets = 1, spread = 0.015, range = 16.0, proj = nil },
    { id = 2, name = "TAC SHOTGUN", short = "SHOTGN", ammo_key = "shells", cost = 1, damage = 16, cooldown = 0.62, pellets = 6, spread = 0.095, range = 11.0, proj = nil },
    { id = 3, name = "PLASMA RIFLE", short = "PLASMA", ammo_key = "cells", cost = 1, damage = 38, cooldown = 0.14, pellets = 1, spread = 0.02, range = 18.0, proj = "proj_plasma" },
}

local ENEMY_SPECS = {
    mutant = { hp = 55, speed = 1.65, damage = 10, range = 0.95, attack_cd = 0.95, score = 120, ranged = false },
    spitter = { hp = 70, speed = 1.25, damage = 14, range = 9.5, attack_cd = 1.75, score = 180, ranged = true, proj = "proj_acid" },
    brute = { hp = 145, speed = 1.45, damage = 20, range = 1.15, attack_cd = 1.2, score = 300, ranged = false },
    boss = { hp = 520, speed = 1.35, damage = 24, range = 13.0, attack_cd = 1.35, score = 1500, ranged = true, proj = "proj_boss" },
}

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function normalize_angle(a)
    while a > math.pi do a = a - math.pi * 2 end
    while a < -math.pi do a = a + math.pi * 2 end
    return a
end

local function notify(state, text, secs)
    state.toast = text
    state.toast_timer = secs or 2.2
end

local function play_sfx(state, id, variant, vol)
    if state.sound_cb then
        pcall(state.sound_cb, id, variant, vol or 80)
    end
end

local function spawn_particles(state, x, y, kind, count, speed)
    for i = 1, count do
        if #state.particles >= 48 then break end
        local a = (i / count) * math.pi * 2 + (state.time * 1.7)
        state.particles[#state.particles + 1] = {
            x = x,
            y = y,
            z = 0.05,
            vx = math.cos(a) * speed,
            vy = math.sin(a) * speed,
            vz = 0.35 + (i % 3) * 0.15,
            life = 0.32 + (i % 3) * 0.10,
            scale = (kind == "fx_boom") and 0.42 or 0.18,
            kind = kind,
        }
    end
end

local function has_line_of_sight(level, x1, y1, x2, y2)
    local dx = x2 - x1
    local dy = y2 - y1
    local dist = math.sqrt(dx * dx + dy * dy)
    if dist < 0.05 then return true end
    local steps = math.ceil(dist / 0.22)
    for i = 1, steps - 1 do
        local t = i / steps
        local sx = math.floor(x1 + dx * t) + 1
        local sy = math.floor(y1 + dy * t) + 1
        local tile = maps.tile_at(level, sx, sy)
        if tile ~= maps.TILE_FLOOR and tile ~= maps.TILE_EXIT then
            if not maps.is_door_tile(tile) then
                return false
            end
            local d = level.doors[sx .. "," .. sy]
            if not d or d.open < 0.65 then
                return false
            end
        end
    end
    return true
end

function game.can_stand(level, x, y, radius)
    local r = radius or game.PLAYER_RADIUS
    local corners = {
        { x - r, y - r },
        { x + r, y - r },
        { x - r, y + r },
        { x + r, y + r },
    }
    for i = 1, 4 do
        local gx = math.floor(corners[i][1]) + 1
        local gy = math.floor(corners[i][2]) + 1
        if not maps.is_passable_for_walk(level, gx, gy) then
            return false
        end
    end
    return true
end

function game.move_with_slide(level, entity, dx, dy, radius)
    local nx = entity.x + dx
    if game.can_stand(level, nx, entity.y, radius) then
        entity.x = nx
    end
    local ny = entity.y + dy
    if game.can_stand(level, entity.x, ny, radius) then
        entity.y = ny
    end
end

function game.new_state(opts)
    local o = opts or {}
    local state = {
        mode = "title",
        time = 0.0,
        run_time = 0.0,
        score = 0,
        high_score = o.high_score or 0,
        best_level = o.best_level or 0,
        kills = 0,
        total_enemies = 0,
        secrets_found = 0,
        show_minimap = false,
        sound_cb = o.sound_cb,
        use_tileset = (o.use_tileset ~= false),
        on_finish = o.on_finish,
        finish_reported = false,
        toast = "",
        toast_timer = 0.0,
        hurt_flash = 0.0,
        pickup_flash = 0.0,
        muzzle_flash = 0.0,
        shake_timer = 0.0,
        shake_mag = 0.0,
        shake_x = 0.0,
        shake_y = 0.0,
        bob_phase = 0.0,
        weapon_recoil = 0.0,
        weapon_cd = 0.0,
        face_timer = 0.0,
        face_mood = "ok",
        last_stats = { primitives = 0, wall_slices = 0, sprites_drawn = 0, sprites_culled = 0 },
        explored = {},
        enemies = {},
        barrels = {},
        pickups = {},
        projectiles = {},
        particles = {},
        keys = { blue = false, yellow = false, red = false },
        weapons_owned = { [1] = true, [2] = false, [3] = false },
        ammo = { pistol = 48, shells = 8, cells = 0 },
        active_weapon = 1,
        player = { x = 2.5, y = 2.5, angle = 0.0, hp = 100, max_hp = 100, armor = 25, max_armor = 100 },
        boss_ref = nil,
        boss_spawned_adds = false,
        level = nil,
    }
    game.load_level(state, 1, true)
    return state
end

function game.load_level(state, index, reset_player)
    local lvl = maps.load(index)
    state.level = lvl
    state.explored = {}
    state.enemies = {}
    state.barrels = {}
    state.pickups = {}
    state.projectiles = {}
    state.particles = {}
    state.keys = { blue = false, yellow = false, red = false }
    state.boss_ref = nil
    state.boss_spawned_adds = false
    state.muzzle_flash = 0
    state.hurt_flash = 0
    state.pickup_flash = 0
    state.weapon_recoil = 0
    state.weapon_cd = 0

    state.player.x = lvl.spawn.x
    state.player.y = lvl.spawn.y
    state.player.angle = lvl.spawn.angle
    if reset_player then
        state.player.hp = 100
        state.player.armor = 25
        state.weapons_owned = { [1] = true, [2] = false, [3] = false }
        state.ammo = { pistol = 48, shells = 8, cells = 0 }
        state.active_weapon = 1
        state.score = 0
        state.run_time = 0.0
        state.kills = 0
        state.secrets_found = 0
        state.finish_reported = false
    else
        -- Carry weapons forward; top up pistol minimum so player cannot soft-lock.
        state.ammo.pistol = math.max(state.ammo.pistol, 36)
        state.player.hp = math.min(state.player.max_hp, state.player.hp + 30)
    end
    if index >= 2 then state.weapons_owned[2] = true end
    if index >= 3 then state.weapons_owned[3] = true end

    for _, e in ipairs(lvl.enemies) do
        local spec = ENEMY_SPECS[e.kind] or ENEMY_SPECS.mutant
        local ent = {
            kind = e.kind,
            x = e.x,
            y = e.y,
            hp = spec.hp,
            max_hp = spec.hp,
            speed = spec.speed,
            damage = spec.damage,
            range = spec.range,
            attack_cd = spec.attack_cd,
            timer = 0.4 + ((e.x + e.y) % 0.6),
            score = spec.score,
            ranged = spec.ranged,
            proj = spec.proj,
            alert = false,
            alive = true,
            flash = 0.0,
        }
        state.enemies[#state.enemies + 1] = ent
        if e.kind == "boss" then
            state.boss_ref = ent
        end
    end
    state.total_enemies = #state.enemies
    for _, b in ipairs(lvl.barrels) do
        state.barrels[#state.barrels + 1] = { x = b.x, y = b.y, hp = 15, alive = true, flash = 0.0, fuse = 0.0 }
    end
    for _, p in ipairs(lvl.pickups) do
        state.pickups[#state.pickups + 1] = { kind = p.kind, x = p.x, y = p.y, alive = true }
    end
    state.toast = lvl.name
    state.toast_timer = 2.6
end

function game.start_new_run(state, start_level)
    game.load_level(state, start_level or 1, true)
    state.mode = "playing"
    play_sfx(state, "menu_move", "default", 80)
end

local function damage_player(state, amount)
    local absorbed = math.floor(math.min(state.player.armor, amount * 0.5))
    state.player.armor = state.player.armor - absorbed
    state.player.hp = state.player.hp - (amount - absorbed)
    state.hurt_flash = 0.35
    state.shake_timer = 0.16
    state.shake_mag = 5.0
    state.face_mood = "hurt"
    state.face_timer = 0.45
    play_sfx(state, "deal_damage", "hurt_m", 80)
    if state.player.hp <= 0 then
        state.player.hp = 0
        state.mode = "gameover"
        if state.score > state.high_score then state.high_score = state.score end
        notify(state, "SIGNAL LOST - MISSION FAILED", 5.0)
    end
end

local function detonate_barrel(state, barrel)
    if not barrel.alive then return end
    barrel.alive = false
    state.shake_timer = 0.30
    state.shake_mag = 10.0
    state.score = state.score + 50
    spawn_particles(state, barrel.x, barrel.y, "fx_boom", 10, 2.8)
    play_sfx(state, "explosion", "default", 100)
    notify(state, "BOOM! BARREL DETONATED", 1.5)

    local radius = 3.2
    for i = 1, #state.enemies do
        local e = state.enemies[i]
        if e.alive then
            local dx, dy = e.x - barrel.x, e.y - barrel.y
            local dist = math.sqrt(dx * dx + dy * dy)
            if dist <= radius then
                local falloff = 1.0 - (dist / (radius + 0.5))
                game.damage_enemy(state, e, math.floor(135 * falloff))
            end
        end
    end
    for i = 1, #state.barrels do
        local other = state.barrels[i]
        if other.alive and other ~= barrel then
            local dx, dy = other.x - barrel.x, other.y - barrel.y
            if dx * dx + dy * dy <= 9.0 then
                other.fuse = 0.08
            end
        end
    end
    local pdx, pdy = state.player.x - barrel.x, state.player.y - barrel.y
    local pdist = math.sqrt(pdx * pdx + pdy * pdy)
    if pdist <= 2.4 then
        damage_player(state, math.floor(38 * (1.0 - pdist / 2.8)))
    end
end

function game.damage_enemy(state, enemy, dmg)
    if not enemy.alive then return end
    enemy.hp = enemy.hp - dmg
    enemy.flash = 0.12
    enemy.alert = true
    if enemy.hp <= 0 then
        enemy.alive = false
        state.kills = state.kills + 1
        state.score = state.score + enemy.score
        state.face_mood = "grin"
        state.face_timer = 0.55
        spawn_particles(state, enemy.x, enemy.y, (enemy.kind == "boss") and "fx_boom" or "fx_spark", (enemy.kind == "boss") and 14 or 6, 2.2)
        play_sfx(state, "mon_death", "zombie_death", 90)
        if enemy.kind == "boss" then
            state.keys.red = true
            state.score = state.score + 500
            notify(state, "OVERLORD PURGED! RED KEY ACQUIRED", 4.0)
        end
    else
        play_sfx(state, "bullet_hit", "hit_flesh", 70)
        if enemy.kind == "boss" and not state.boss_spawned_adds and enemy.hp <= enemy.max_hp * 0.5 then
            state.boss_spawned_adds = true
            local spec = ENEMY_SPECS.mutant
            for _, off in ipairs({ { -2.0, -2.0 }, { -2.0, 2.0 } }) do
                local nx, ny = enemy.x + off[1], enemy.y + off[2]
                if game.can_stand(state.level, nx, ny, 0.35) then
                    state.enemies[#state.enemies + 1] = {
                        kind = "mutant", x = nx, y = ny, hp = spec.hp, max_hp = spec.hp,
                        speed = spec.speed, damage = spec.damage, range = spec.range,
                        attack_cd = spec.attack_cd, timer = 0.5, score = spec.score,
                        ranged = false, alert = true, alive = true, flash = 0.0,
                    }
                    state.total_enemies = state.total_enemies + 1
                end
            end
            notify(state, "OVERLORD SUMMONS REINFORCEMENTS!", 2.5)
        end
    end
end

local function fire_hitscan(state, angle, max_range, dmg)
    local rdx, rdy = math.cos(angle), math.sin(angle)
    local best_dist = max_range
    local best_enemy = nil
    local best_barrel = nil

    -- Wall limit raymarch (fast coarse step).
    local wall_dist = max_range
    local steps = math.ceil(max_range / 0.14)
    for i = 1, steps do
        local d = i * 0.14
        local gx = math.floor(state.player.x + rdx * d) + 1
        local gy = math.floor(state.player.y + rdy * d) + 1
        local t = maps.tile_at(state.level, gx, gy)
        if t ~= maps.TILE_FLOOR and t ~= maps.TILE_EXIT then
            if not maps.is_door_tile(t) or not state.level.doors[gx .. "," .. gy] or state.level.doors[gx .. "," .. gy].open < 0.65 then
                wall_dist = d
                break
            end
        end
    end
    best_dist = wall_dist

    for i = 1, #state.enemies do
        local e = state.enemies[i]
        if e.alive then
            local vx, vy = e.x - state.player.x, e.y - state.player.y
            local proj = vx * rdx + vy * rdy
            if proj > 0.2 and proj < best_dist then
                local perp = math.abs(vx * rdy - vy * rdx)
                local hit_r = (e.kind == "boss") and 0.62 or ((e.kind == "brute") and 0.44 or 0.36)
                if perp <= hit_r then
                    best_dist = proj
                    best_enemy = e
                    best_barrel = nil
                end
            end
        end
    end

    for i = 1, #state.barrels do
        local b = state.barrels[i]
        if b.alive then
            local vx, vy = b.x - state.player.x, b.y - state.player.y
            local proj = vx * rdx + vy * rdy
            if proj > 0.2 and proj < best_dist then
                local perp = math.abs(vx * rdy - vy * rdx)
                if perp <= 0.32 then
                    best_dist = proj
                    best_barrel = b
                    best_enemy = nil
                end
            end
        end
    end

    if best_enemy then
        game.damage_enemy(state, best_enemy, dmg)
        spawn_particles(state, best_enemy.x, best_enemy.y, "fx_spark", 3, 1.4)
    elseif best_barrel then
        best_barrel.hp = best_barrel.hp - dmg
        best_barrel.flash = 0.12
        if best_barrel.hp <= 0 then
            detonate_barrel(state, best_barrel)
        end
    else
        local hx = state.player.x + rdx * math.max(0.1, wall_dist - 0.12)
        local hy = state.player.y + rdy * math.max(0.1, wall_dist - 0.12)
        spawn_particles(state, hx, hy, "fx_spark", 2, 1.0)
    end
end

function game.fire_weapon(state)
    if state.weapon_cd > 0 then return false end
    local w = game.WEAPONS[state.active_weapon]
    local ammo = state.ammo[w.ammo_key] or 0
    if ammo < w.cost then
        if state.active_weapon == 1 then
            state.ammo.pistol = 12
            notify(state, "EMERGENCY CELL RECHARGED", 1.2)
            ammo = 12
        else
            state.active_weapon = 1
            notify(state, "OUT OF AMMO - SWITCHED TO PISTOL", 1.4)
            return false
        end
    end
    state.ammo[w.ammo_key] = ammo - w.cost
    state.weapon_cd = w.cooldown
    state.muzzle_flash = 0.08
    state.weapon_recoil = (w.id == 2) and 1.0 or 0.55
    state.shake_timer = (w.id == 2) and 0.12 or 0.05
    state.shake_mag = (w.id == 2) and 5.5 or 1.8
    play_sfx(state, "fire_gun", (w.id == 2) and "shotgun" or "pistol", 85)

    if w.proj then
        local a = state.player.angle + (math.sin(state.time * 27.3) * w.spread)
        state.projectiles[#state.projectiles + 1] = {
            kind = w.proj,
            owner = "player",
            x = state.player.x + math.cos(a) * 0.4,
            y = state.player.y + math.sin(a) * 0.4,
            vx = math.cos(a) * 10.5,
            vy = math.sin(a) * 10.5,
            damage = w.damage,
            life = 2.2,
            alive = true,
        }
    else
        for i = 1, w.pellets do
            local offset = 0
            if w.pellets > 1 then
                offset = ((i - 1) / (w.pellets - 1) - 0.5) * 2.0 * w.spread
            else
                offset = math.sin(state.time * 19.1) * w.spread
            end
            fire_hitscan(state, state.player.angle + offset, w.range, w.damage)
        end
    end
    return true
end

function game.try_interact(state)
    local tx = state.player.x + math.cos(state.player.angle) * 1.15
    local ty = state.player.y + math.sin(state.player.angle) * 1.15
    local gx, gy = math.floor(tx) + 1, math.floor(ty) + 1
    local tile = maps.tile_at(state.level, gx, gy)
    if not maps.is_door_tile(tile) then
        return false
    end
    local door = state.level.doors[gx .. "," .. gy]
    if not door then return false end
    local req = maps.required_key(tile)
    if req and not state.keys[req] then
        notify(state, "LOCKED: NEED " .. string.upper(req) .. " KEYCARD", 2.0)
        play_sfx(state, "menu_error", "default", 80)
        return false
    end
    if tile == maps.TILE_SECRET and not door.discovered then
        door.discovered = true
        state.secrets_found = state.secrets_found + 1
        state.score = state.score + 250
        notify(state, "SECRET AREA FOUND! +250", 2.6)
        state.face_mood = "grin"
        state.face_timer = 0.8
    end
    door.target = 1.0
    door.timer = 5.5
    play_sfx(state, "door_open", "default", 80)
    return true
end

local function update_doors(state, dt)
    for _, door in pairs(state.level.doors) do
        local px = math.floor(state.player.x) + 1
        local py = math.floor(state.player.y) + 1
        -- Auto-open plain unlocked sliding doors on close bump.
        if door.tile == maps.TILE_DOOR and math.abs(px - door.x) + math.abs(py - door.y) <= 1 then
            door.target = 1.0
            door.timer = 3.5
        end
        if door.target > door.open then
            door.open = math.min(1.0, door.open + dt * 2.2)
        elseif door.target < door.open then
            door.open = math.max(0.0, door.open - dt * 1.8)
        end
        if door.target >= 1.0 and door.tile ~= maps.TILE_SECRET then
            door.timer = door.timer - dt
            if door.timer <= 0 and (px ~= door.x or py ~= door.y) then
                door.target = 0.0
            end
        end
    end
end

local function update_pickups(state)
    for i = 1, #state.pickups do
        local p = state.pickups[i]
        if p.alive then
            local dx, dy = p.x - state.player.x, p.y - state.player.y
            if dx * dx + dy * dy <= 0.49 then
                local used = false
                if p.kind == "medkit" and state.player.hp < state.player.max_hp then
                    state.player.hp = math.min(state.player.max_hp, state.player.hp + 30)
                    notify(state, "+30 HEALTH", 1.5)
                    used = true
                elseif p.kind == "armor" and state.player.armor < state.player.max_armor then
                    state.player.armor = math.min(state.player.max_armor, state.player.armor + 35)
                    notify(state, "+35 ARMOR", 1.5)
                    used = true
                elseif p.kind == "ammo_pistol" then
                    state.ammo.pistol = math.min(180, state.ammo.pistol + 24)
                    notify(state, "+24 PULSE AMMO", 1.4)
                    used = true
                elseif p.kind == "ammo_shells" then
                    state.ammo.shells = math.min(64, state.ammo.shells + 8)
                    notify(state, "+8 SHOTGUN SHELLS", 1.4)
                    used = true
                elseif p.kind == "ammo_cells" then
                    state.ammo.cells = math.min(120, state.ammo.cells + 24)
                    notify(state, "+24 PLASMA CELLS", 1.4)
                    used = true
                elseif p.kind == "weapon_shotgun" then
                    state.weapons_owned[2] = true
                    state.ammo.shells = math.min(64, state.ammo.shells + 12)
                    state.active_weapon = 2
                    state.score = state.score + 100
                    notify(state, "TACTICAL SHOTGUN ACQUIRED!", 2.2)
                    used = true
                elseif p.kind == "weapon_plasma" then
                    state.weapons_owned[3] = true
                    state.ammo.cells = math.min(120, state.ammo.cells + 36)
                    state.active_weapon = 3
                    state.score = state.score + 150
                    notify(state, "PURIFIER PLASMA RIFLE ACQUIRED!", 2.4)
                    used = true
                elseif p.kind == "key_blue" then
                    state.keys.blue = true
                    state.score = state.score + 150
                    notify(state, "BLUE KEYCARD ACQUIRED!", 2.4)
                    used = true
                elseif p.kind == "key_yellow" then
                    state.keys.yellow = true
                    state.score = state.score + 150
                    notify(state, "YELLOW KEYCARD ACQUIRED!", 2.4)
                    used = true
                elseif p.kind == "key_red" then
                    state.keys.red = true
                    state.score = state.score + 200
                    notify(state, "RED KEYCARD ACQUIRED!", 2.4)
                    used = true
                end
                if used then
                    p.alive = false
                    state.pickup_flash = 0.22
                    state.face_mood = "grin"
                    state.face_timer = 0.4
                    play_sfx(state, "pickup", "default", 75)
                end
            end
        end
    end
end

local function update_enemies(state, dt)
    for i = 1, #state.enemies do
        local e = state.enemies[i]
        if e.alive then
            if e.flash > 0 then e.flash = math.max(0, e.flash - dt) end
            local dx, dy = state.player.x - e.x, state.player.y - e.y
            local dist = math.sqrt(dx * dx + dy * dy)
            local los = dist < 13.0 and has_line_of_sight(state.level, e.x, e.y, state.player.x, state.player.y)
            if los then e.alert = true end
            if e.alert then
                e.timer = e.timer - dt
                if e.ranged and los and dist < e.range and e.timer <= 0 then
                    local base_a = math.atan(dy, dx)
                    local count = (e.kind == "boss") and 3 or 1
                    for s = 1, count do
                        local spread = (count == 1) and 0 or ((s - 2) * 0.16)
                        local a = base_a + spread
                        state.projectiles[#state.projectiles + 1] = {
                            kind = e.proj,
                            owner = "enemy",
                            x = e.x + math.cos(a) * 0.45,
                            y = e.y + math.sin(a) * 0.45,
                            vx = math.cos(a) * ((e.kind == "boss") and 5.8 or 4.6),
                            vy = math.sin(a) * ((e.kind == "boss") and 5.8 or 4.6),
                            damage = e.damage,
                            life = 3.5,
                            alive = true,
                        }
                    end
                    e.timer = (e.kind == "boss" and e.hp <= e.max_hp * 0.5) and 0.92 or e.attack_cd
                elseif not e.ranged and dist <= e.range and e.timer <= 0 then
                    damage_player(state, e.damage)
                    e.timer = e.attack_cd
                elseif dist > 0.72 then
                    local step = e.speed * dt
                    game.move_with_slide(state.level, e, (dx / dist) * step, (dy / dist) * step, 0.30)
                end
            end
        end
    end
end

local function update_projectiles(state, dt)
    local kept = {}
    for i = 1, #state.projectiles do
        local p = state.projectiles[i]
        if p.alive then
            p.life = p.life - dt
            p.x = p.x + p.vx * dt
            p.y = p.y + p.vy * dt
            local gx, gy = math.floor(p.x) + 1, math.floor(p.y) + 1
            local tile = maps.tile_at(state.level, gx, gy)
            local hit_wall = (tile ~= maps.TILE_FLOOR and tile ~= maps.TILE_EXIT)
                and (not maps.is_door_tile(tile) or not state.level.doors[gx .. "," .. gy] or state.level.doors[gx .. "," .. gy].open < 0.65)
            if p.life <= 0 or hit_wall then
                p.alive = false
                spawn_particles(state, p.x - p.vx * dt, p.y - p.vy * dt, (p.kind == "proj_acid") and "fx_acid" or "fx_plasma", 3, 1.3)
            elseif p.owner == "player" then
                for j = 1, #state.enemies do
                    local e = state.enemies[j]
                    if e.alive and (e.x - p.x)^2 + (e.y - p.y)^2 <= ((e.kind == "boss") and 0.42 or 0.22) then
                        p.alive = false
                        game.damage_enemy(state, e, p.damage)
                        spawn_particles(state, p.x, p.y, "fx_plasma", 4, 1.6)
                        break
                    end
                end
                if p.alive then
                    for j = 1, #state.barrels do
                        local b = state.barrels[j]
                        if b.alive and (b.x - p.x)^2 + (b.y - p.y)^2 <= 0.18 then
                            p.alive = false
                            detonate_barrel(state, b)
                            break
                        end
                    end
                end
            else
                if (state.player.x - p.x)^2 + (state.player.y - p.y)^2 <= 0.16 then
                    p.alive = false
                    damage_player(state, p.damage)
                end
            end
        end
        if p.alive then
            kept[#kept + 1] = p
        end
    end
    state.projectiles = kept
end

local function update_particles_and_barrels(state, dt)
    local kept = {}
    for i = 1, #state.particles do
        local pt = state.particles[i]
        pt.life = pt.life - dt
        if pt.life > 0 then
            pt.x = pt.x + pt.vx * dt
            pt.y = pt.y + pt.vy * dt
            pt.z = pt.z + pt.vz * dt
            pt.vz = pt.vz - dt * 1.4
            kept[#kept + 1] = pt
        end
    end
    state.particles = kept

    for i = 1, #state.barrels do
        local b = state.barrels[i]
        if b.flash > 0 then b.flash = math.max(0, b.flash - dt) end
        if b.alive and b.fuse > 0 then
            b.fuse = b.fuse - dt
            if b.fuse <= 0 then
                detonate_barrel(state, b)
            end
        end
    end
end

local function mark_explored(state)
    local px = math.floor(state.player.x) + 1
    local py = math.floor(state.player.y) + 1
    for dy = -4, 4 do
        for dx = -4, 4 do
            local gx, gy = px + dx, py + dy
            if gx >= 1 and gy >= 1 and gx <= state.level.width and gy <= state.level.height then
                state.explored[gx .. "," .. gy] = true
            end
        end
    end
end

local function check_exit(state)
    local ex = state.level.exit_pos
    if not ex then return end
    local dx = state.player.x - (ex.x - 0.5)
    local dy = state.player.y - (ex.y - 0.5)
    if dx * dx + dy * dy <= 0.72 then
        if state.level.index == maps.count() and state.boss_ref and state.boss_ref.alive then
            notify(state, "DEFEAT THE PURIFIER OVERLORD FIRST!", 1.2)
            return
        end
        state.score = state.score + 500
        if state.level.index > state.best_level then
            state.best_level = state.level.index
        end
        if state.score > state.high_score then
            state.high_score = state.score
        end
        if state.level.index < maps.count() then
            state.mode = "level_clear"
            notify(state, "SECTOR CLEARED! +500", 3.5)
        else
            state.mode = "victory"
            notify(state, "REACTOR PURIFIED - VICTORY!", 5.0)
            if not state.finish_reported and state.on_finish then
                state.finish_reported = true
                pcall(state.on_finish, state.score, state.best_level, true)
            end
        end
    end
end

function game.step(state, dt_raw, inp)
    local dt = clamp(dt_raw or 0.016, 0.0, 0.05)
    state.time = state.time + dt
    if state.toast_timer > 0 then state.toast_timer = math.max(0, state.toast_timer - dt) end
    if state.hurt_flash > 0 then state.hurt_flash = math.max(0, state.hurt_flash - dt) end
    if state.pickup_flash > 0 then state.pickup_flash = math.max(0, state.pickup_flash - dt) end
    if state.muzzle_flash > 0 then state.muzzle_flash = math.max(0, state.muzzle_flash - dt) end
    if state.weapon_recoil > 0 then state.weapon_recoil = math.max(0, state.weapon_recoil - dt * 4.5) end
    if state.weapon_cd > 0 then state.weapon_cd = math.max(0, state.weapon_cd - dt) end
    if state.face_timer > 0 then
        state.face_timer = math.max(0, state.face_timer - dt)
        if state.face_timer == 0 then state.face_mood = "ok" end
    end
    if state.shake_timer > 0 then
        state.shake_timer = math.max(0, state.shake_timer - dt)
        state.shake_x = math.sin(state.time * 73.0) * state.shake_mag * (state.shake_timer / 0.30)
        state.shake_y = math.cos(state.time * 91.0) * state.shake_mag * (state.shake_timer / 0.30)
    else
        state.shake_x, state.shake_y = 0.0, 0.0
    end

    local input = inp or {}
    if state.mode == "title" then
        -- Gentle idle showcase camera sweep on title screen.
        state.player.angle = math.sin(state.time * 0.45) * 0.42
        return
    end
    if state.mode == "paused" then
        if input.pause_pressed then state.mode = "playing" end
        return
    end
    if state.mode == "level_clear" then
        if input.confirm_pressed then
            game.load_level(state, state.level.index + 1, false)
            state.mode = "playing"
        end
        return
    end
    if state.mode == "victory" or state.mode == "gameover" then
        if input.confirm_pressed then
            game.start_new_run(state, 1)
        end
        return
    end

    -- Playing mode.
    state.run_time = state.run_time + dt
    if input.pause_pressed then
        state.mode = "paused"
        return
    end
    if input.map_pressed then
        state.show_minimap = not state.show_minimap
    end
    if input.weapon_slot and state.weapons_owned[input.weapon_slot] then
        state.active_weapon = input.weapon_slot
    elseif input.cycle_weapon then
        for off = 1, 3 do
            local next_slot = ((state.active_weapon - 1 + off) % 3) + 1
            if state.weapons_owned[next_slot] then
                state.active_weapon = next_slot
                break
            end
        end
    end

    local turn = 0.0
    if input.turn_left then turn = turn - 1.0 end
    if input.turn_right then turn = turn + 1.0 end
    if input.turn_delta then turn = turn + input.turn_delta end
    state.player.angle = normalize_angle(state.player.angle + turn * game.TURN_SPEED * dt)

    local fwd = (input.forward and 1 or 0) - (input.back and 1 or 0)
    local strafe = (input.strafe_right and 1 or 0) - (input.strafe_left and 1 or 0)
    if fwd ~= 0 or strafe ~= 0 then
        local len = math.sqrt(fwd * fwd + strafe * strafe)
        fwd, strafe = fwd / len, strafe / len
        local spd = input.sprint and game.SPRINT_SPEED or game.WALK_SPEED
        local dir_x, dir_y = math.cos(state.player.angle), math.sin(state.player.angle)
        local right_x, right_y = -dir_y, dir_x
        game.move_with_slide(
            state.level,
            state.player,
            (dir_x * fwd + right_x * strafe) * spd * dt,
            (dir_y * fwd + right_y * strafe) * spd * dt,
            game.PLAYER_RADIUS
        )
        state.bob_phase = state.bob_phase + dt * (input.sprint and 11.5 or 8.2)
    end

    if input.use_pressed then
        game.try_interact(state)
    end
    if input.fire then
        game.fire_weapon(state)
    end

    update_doors(state, dt)
    update_pickups(state)
    update_enemies(state, dt)
    update_projectiles(state, dt)
    update_particles_and_barrels(state, dt)
    mark_explored(state)
    check_exit(state)
end

return game
