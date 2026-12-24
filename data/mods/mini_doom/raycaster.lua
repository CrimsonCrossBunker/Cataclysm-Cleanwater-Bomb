-- Original pure-Lua DDA 2.5D raycaster with 1D Z-buffer sprite clipping
-- and strict per-frame primitive budget guard (< 3,500 primitives).
-- Licensed under CC-BY-SA-3.0 as part of Cataclysm: Cleanwater Bomb.

local maps = require("maps")

local raycaster = {}

raycaster.COLS = 192
raycaster.MAX_PRIMS = 3400
raycaster.MAX_DIST = 26.0
raycaster.FOV = 0.66

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function lerp(a, b, t)
    return a + (b - a) * t
end

-- Tile color palettes: { base RGB, accent RGB, trim RGB }
local WALL_PALETTE = {
    [maps.TILE_STEEL] = {
        base = { 0.36, 0.43, 0.54 },
        accent = { 0.24, 0.30, 0.39 },
        trim = { 0.56, 0.66, 0.78 },
    },
    [maps.TILE_HAZARD] = {
        base = { 0.30, 0.31, 0.34 },
        accent = { 0.88, 0.64, 0.14 },
        trim = { 0.18, 0.18, 0.20 },
    },
    [maps.TILE_LAB] = {
        base = { 0.54, 0.66, 0.64 },
        accent = { 0.18, 0.78, 0.62 },
        trim = { 0.34, 0.44, 0.44 },
    },
    [maps.TILE_REACTOR] = {
        base = { 0.34, 0.22, 0.26 },
        accent = { 0.96, 0.34, 0.22 },
        trim = { 0.26, 0.84, 0.96 },
    },
    [maps.TILE_DOOR] = {
        base = { 0.44, 0.48, 0.55 },
        accent = { 0.76, 0.82, 0.90 },
        trim = { 0.22, 0.25, 0.30 },
    },
    [maps.TILE_DOOR_BLUE] = {
        base = { 0.28, 0.42, 0.68 },
        accent = { 0.24, 0.78, 1.00 },
        trim = { 0.14, 0.22, 0.36 },
    },
    [maps.TILE_DOOR_YELLOW] = {
        base = { 0.56, 0.48, 0.20 },
        accent = { 1.00, 0.84, 0.18 },
        trim = { 0.28, 0.24, 0.10 },
    },
    [maps.TILE_DOOR_RED] = {
        base = { 0.56, 0.20, 0.24 },
        accent = { 1.00, 0.24, 0.28 },
        trim = { 0.28, 0.10, 0.12 },
    },
    [maps.TILE_EXIT] = {
        base = { 0.16, 0.34, 0.24 },
        accent = { 0.22, 1.00, 0.52 },
        trim = { 0.08, 0.18, 0.12 },
    },
}

local function make_drawer(ctx, stats, max_prims)
    local d = {}
    function d.can_draw(cost)
        if stats.primitives + (cost or 1) > max_prims then
            stats.budget_clamped = true
            return false
        end
        return true
    end
    function d.rect(x, y, w, h, r, g, b, a)
        if w <= 0 or h <= 0 then return false end
        if stats.primitives >= max_prims then
            stats.budget_clamped = true
            return false
        end
        stats.primitives = stats.primitives + 1
        ctx:rect(x, y, w, h, clamp(r, 0, 1), clamp(g, 0, 1), clamp(b, 0, 1), clamp(a or 1, 0, 1))
        return true
    end
    function d.sprite(id, x, y, w, h)
        if w <= 0 or h <= 0 then return false end
        if stats.primitives >= max_prims then
            stats.budget_clamped = true
            return false
        end
        stats.primitives = stats.primitives + 1
        return ctx:sprite(id, x, y, w, h)
    end
    function d.text(x, y, s, r, g, b, a)
        if stats.primitives >= max_prims then
            stats.budget_clamped = true
            return false
        end
        stats.primitives = stats.primitives + 1
        ctx:text(x, y, s, clamp(r, 0, 1), clamp(g, 0, 1), clamp(b, 0, 1), clamp(a or 1, 0, 1))
        return true
    end
    return d
end

local function wall_color_for(tile, theme, side, dist, fog, u, time_s)
    local eff_tile = tile
    if tile == maps.TILE_SECRET then
        if theme == "lab" then
            eff_tile = maps.TILE_LAB
        elseif theme == "reactor" then
            eff_tile = maps.TILE_REACTOR
        else
            eff_tile = maps.TILE_STEEL
        end
    end
    local pal = WALL_PALETTE[eff_tile] or WALL_PALETTE[maps.TILE_STEEL]
    local r, g, b = pal.base[1], pal.base[2], pal.base[3]
    local ar, ag, ab = pal.accent[1], pal.accent[2], pal.accent[3]
    local tr, tg, tb = pal.trim[1], pal.trim[2], pal.trim[3]

    -- Architectural seam modulation from horizontal texture coordinate u.
    local seam = (u < 0.05 or u > 0.95) and 0.72 or ((u > 0.48 and u < 0.52) and 0.86 or 1.0)
    if tile == maps.TILE_SECRET then
        -- Very subtle clue seam on secret push walls.
        seam = (u > 0.46 and u < 0.54) and 0.80 or 0.96
    end
    if tile == maps.TILE_EXIT then
        local pulse = 0.65 + 0.35 * math.sin(time_s * 5.0)
        ar, ag, ab = ar * pulse, ag * pulse, ab * pulse
    elseif tile == maps.TILE_REACTOR then
        local pulse = 0.72 + 0.28 * math.sin(time_s * 3.2 + u * 6.0)
        ar, ag, ab = ar * pulse, ag * pulse, ab * pulse
    end

    local shade = ((side == 1) and 0.68 or 1.0) * seam
    local fog_t = clamp((dist - 1.5) / 14.5, 0.0, 0.86)
    r = lerp(r * shade, fog[1], fog_t)
    g = lerp(g * shade, fog[2], fog_t)
    b = lerp(b * shade, fog[3], fog_t)
    ar = lerp(ar * ((side == 1) and 0.80 or 1.0), fog[1], fog_t * 0.65)
    ag = lerp(ag * ((side == 1) and 0.80 or 1.0), fog[2], fog_t * 0.65)
    ab = lerp(ab * ((side == 1) and 0.80 or 1.0), fog[3], fog_t * 0.65)
    tr = lerp(tr * shade, fog[1], fog_t)
    tg = lerp(tg * shade, fog[2], fog_t)
    tb = lerp(tb * shade, fog[3], fog_t)
    return r, g, b, ar, ag, ab, tr, tg, tb
end

local function cast_single_ray(level, ox, oy, rdx, rdy)
    local mx = math.floor(ox) + 1
    local my = math.floor(oy) + 1
    local delta_x = (rdx == 0) and 1e30 or math.abs(1.0 / rdx)
    local delta_y = (rdy == 0) and 1e30 or math.abs(1.0 / rdy)

    local step_x, side_x
    if rdx < 0 then
        step_x = -1
        side_x = (ox - (mx - 1)) * delta_x
    else
        step_x = 1
        side_x = (mx - ox) * delta_x
    end

    local step_y, side_y
    if rdy < 0 then
        step_y = -1
        side_y = (oy - (my - 1)) * delta_y
    else
        step_y = 1
        side_y = (my - oy) * delta_y
    end

    local hit_side = 0
    local tile = maps.TILE_FLOOR
    local dist = raycaster.MAX_DIST
    local wall_u = 0.0

    for _ = 1, 48 do
        if side_x < side_y then
            side_x = side_x + delta_x
            mx = mx + step_x
            hit_side = 0
        else
            side_y = side_y + delta_y
            my = my + step_y
            hit_side = 1
        end
        if mx < 1 or my < 1 or mx > level.width or my > level.height then
            tile = maps.TILE_STEEL
            dist = (hit_side == 0) and (side_x - delta_x) or (side_y - delta_y)
            break
        end
        local t = level.tiles[my][mx]
        if t ~= maps.TILE_FLOOR then
            local raw_dist = (hit_side == 0) and (side_x - delta_x) or (side_y - delta_y)
            local hit_pos
            if hit_side == 0 then
                hit_pos = oy + raw_dist * rdy
            else
                hit_pos = ox + raw_dist * rdx
            end
            wall_u = hit_pos - math.floor(hit_pos)
            if maps.is_door_tile(t) then
                local door = level.doors[mx .. "," .. my]
                local open = door and door.open or 0.0
                -- Sliding door recess check: ray passes through opened portion.
                if wall_u >= open then
                    tile = t
                    dist = raw_dist + 0.01
                    break
                end
            else
                tile = t
                dist = raw_dist
                break
            end
        end
    end

    if dist < 0.05 then dist = 0.05 end
    return dist, tile, hit_side, wall_u
end

local function draw_background(d, level, vx, vy, vw, vh)
    local half_h = vh * 0.5
    local ceil_n = #level.ceil
    local band_ch = half_h / ceil_n
    for i = 1, ceil_n do
        local c = level.ceil[i]
        d.rect(vx, vy + (i - 1) * band_ch, vw, band_ch + 1, c[1], c[2], c[3], 1.0)
    end
    local floor_n = #level.floor
    local band_fh = half_h / floor_n
    for i = 1, floor_n do
        local c = level.floor[i]
        d.rect(vx, vy + half_h + (i - 1) * band_fh, vw, band_fh + 1, c[1], c[2], c[3], 1.0)
    end
end

local function draw_wall_column(d, level, col_x, col_w, vy, vh, dist, tile, side, u, time_s, shake_y)
    local raw_line_h = math.floor(vh / dist)
    local y_start = math.floor((vh - raw_line_h) * 0.5 + shake_y)
    local y_end = y_start + raw_line_h
    local cy0 = math.max(0, y_start)
    local cy1 = math.min(vh, y_end)
    local draw_h = cy1 - cy0
    if draw_h <= 0 then return end

    local r, g, b, ar, ag, ab, tr, tg, tb = wall_color_for(tile, level.theme, side, dist, level.fog, u, time_s)
    d.rect(col_x, vy + cy0, col_w + 0.5, draw_h, r, g, b, 1.0)

    -- Skip extra architectural bands for very distant thin slices to keep primitives low.
    if raw_line_h < 28 or not d.can_draw(2) then return end

    if tile == maps.TILE_HAZARD then
        local stripe_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.72))
        local stripe_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.86))
        if stripe_y1 > stripe_y0 then
            local is_dark = ((math.floor(u * 8) % 2) == 0)
            if is_dark then
                d.rect(col_x, vy + stripe_y0, col_w + 0.5, stripe_y1 - stripe_y0, tr, tg, tb, 1.0)
            else
                d.rect(col_x, vy + stripe_y0, col_w + 0.5, stripe_y1 - stripe_y0, ar, ag, ab, 1.0)
            end
        end
    elseif tile == maps.TILE_LAB then
        local band_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.42))
        local band_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.50))
        if band_y1 > band_y0 then
            d.rect(col_x, vy + band_y0, col_w + 0.5, band_y1 - band_y0, ar, ag, ab, 1.0)
        end
    elseif tile == maps.TILE_REACTOR then
        local core_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.36))
        local core_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.56))
        if core_y1 > core_y0 then
            if u > 0.25 and u < 0.75 then
                d.rect(col_x, vy + core_y0, col_w + 0.5, core_y1 - core_y0, ar, ag, ab, 1.0)
            else
                d.rect(col_x, vy + core_y0, col_w + 0.5, core_y1 - core_y0, tr, tg, tb, 1.0)
            end
        end
    elseif maps.is_door_tile(tile) and tile ~= maps.TILE_SECRET then
        local lock_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.44))
        local lock_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.58))
        if lock_y1 > lock_y0 then
            d.rect(col_x, vy + lock_y0, col_w + 0.5, lock_y1 - lock_y0, ar, ag, ab, 1.0)
        end
    elseif tile == maps.TILE_EXIT then
        local exit_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.25))
        local exit_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.75))
        if exit_y1 > exit_y0 and u > 0.16 and u < 0.84 then
            d.rect(col_x, vy + exit_y0, col_w + 0.5, exit_y1 - exit_y0, ar, ag, ab, 1.0)
        end
    else
        local trim_y0 = math.max(cy0, math.floor(y_start + raw_line_h * 0.08))
        local trim_y1 = math.min(cy1, math.floor(y_start + raw_line_h * 0.14))
        if trim_y1 > trim_y0 then
            d.rect(col_x, vy + trim_y0, col_w + 0.5, trim_y1 - trim_y0, tr, tg, tb, 1.0)
        end
    end
end

local SPRITE_STYLE = {
    mutant = { tile = "mon_zombie", body = { 0.34, 0.58, 0.32 }, head = { 0.48, 0.72, 0.42 }, eye = { 1.0, 0.25, 0.18 }, w = 0.56, h = 0.78 },
    spitter = { tile = "mon_zombie_spitter", body = { 0.22, 0.52, 0.36 }, head = { 0.36, 0.88, 0.38 }, eye = { 0.9, 1.0, 0.2 }, w = 0.54, h = 0.76 },
    brute = { tile = "mon_zombie_brute", body = { 0.48, 0.24, 0.28 }, head = { 0.62, 0.32, 0.34 }, eye = { 1.0, 0.65, 0.12 }, w = 0.72, h = 0.88 },
    boss = { tile = "mon_zombie_hulk", body = { 0.38, 0.14, 0.20 }, head = { 0.78, 0.22, 0.24 }, eye = { 0.25, 0.95, 1.0 }, w = 0.92, h = 0.98 },
    barrel = { tile = "barrel_big", body = { 0.82, 0.18, 0.16 }, head = { 0.96, 0.72, 0.18 }, eye = { 0.16, 0.16, 0.18 }, w = 0.48, h = 0.58 },
    medkit = { tile = "bandages", body = { 0.90, 0.92, 0.94 }, head = { 0.92, 0.18, 0.20 }, eye = { 0.92, 0.18, 0.20 }, w = 0.38, h = 0.34 },
    armor = { tile = "vest", body = { 0.20, 0.64, 0.84 }, head = { 0.56, 0.86, 1.00 }, eye = { 0.10, 0.28, 0.42 }, w = 0.42, h = 0.42 },
    ammo_pistol = { tile = "9mm", body = { 0.66, 0.56, 0.26 }, head = { 0.94, 0.80, 0.34 }, eye = { 0.24, 0.20, 0.12 }, w = 0.34, h = 0.28 },
    ammo_shells = { tile = "shot_00", body = { 0.74, 0.22, 0.20 }, head = { 0.92, 0.78, 0.24 }, eye = { 0.20, 0.16, 0.12 }, w = 0.36, h = 0.28 },
    ammo_cells = { tile = "223", body = { 0.16, 0.58, 0.84 }, head = { 0.46, 0.96, 1.00 }, eye = { 0.08, 0.24, 0.38 }, w = 0.36, h = 0.30 },
    weapon_shotgun = { tile = "shot_00", body = { 0.28, 0.30, 0.34 }, head = { 0.62, 0.40, 0.22 }, eye = { 0.92, 0.86, 0.62 }, w = 0.58, h = 0.28 },
    weapon_plasma = { tile = "223", body = { 0.22, 0.36, 0.48 }, head = { 0.24, 0.92, 1.00 }, eye = { 0.92, 0.98, 1.00 }, w = 0.60, h = 0.32 },
    key_blue = { tile = "id_science", body = { 0.18, 0.66, 1.00 }, head = { 0.68, 0.92, 1.00 }, eye = { 1.00, 1.00, 1.00 }, w = 0.32, h = 0.26 },
    key_yellow = { tile = "id_science", body = { 1.00, 0.80, 0.18 }, head = { 1.00, 0.96, 0.62 }, eye = { 1.00, 1.00, 1.00 }, w = 0.32, h = 0.26 },
    key_red = { tile = "id_science", body = { 1.00, 0.24, 0.26 }, head = { 1.00, 0.68, 0.68 }, eye = { 1.00, 1.00, 1.00 }, w = 0.32, h = 0.26 },
    proj_acid = { tile = "fd_acid", body = { 0.34, 0.98, 0.24 }, head = { 0.82, 1.00, 0.52 }, eye = { 1.0, 1.0, 1.0 }, w = 0.24, h = 0.24 },
    proj_plasma = { tile = "fd_fire", body = { 0.20, 0.84, 1.00 }, head = { 0.84, 0.98, 1.00 }, eye = { 1.0, 1.0, 1.0 }, w = 0.26, h = 0.26 },
    proj_boss = { tile = "fd_fire", body = { 1.00, 0.32, 0.18 }, head = { 1.00, 0.88, 0.34 }, eye = { 1.0, 1.0, 1.0 }, w = 0.32, h = 0.32 },
    fx_boom = { tile = nil, body = { 1.00, 0.52, 0.14 }, head = { 1.00, 0.92, 0.42 }, eye = { 1.0, 0.22, 0.12 }, w = 0.48, h = 0.48 },
    fx_spark = { tile = nil, body = { 1.00, 0.88, 0.36 }, head = { 1.00, 1.00, 0.85 }, eye = { 1.0, 0.5, 0.1 }, w = 0.16, h = 0.16 },
    fx_acid = { tile = nil, body = { 0.40, 0.98, 0.28 }, head = { 0.82, 1.00, 0.56 }, eye = { 0.2, 0.8, 0.2 }, w = 0.18, h = 0.18 },
    fx_plasma = { tile = nil, body = { 0.26, 0.90, 1.00 }, head = { 0.88, 1.00, 1.00 }, eye = { 0.1, 0.5, 1.0 }, w = 0.18, h = 0.18 },
}

local function draw_vector_sprite(d, kind, style, sx, sy, sw, sh, fog, dist, flash_t, bob_y)
    local ft = clamp((dist - 1.5) / 14.5, 0.0, 0.72)
    local br = lerp(style.body[1], fog[1], ft)
    local bg = lerp(style.body[2], fog[2], ft)
    local bb = lerp(style.body[3], fog[3], ft)
    local hr = lerp(style.head[1], fog[1], ft)
    local hg = lerp(style.head[2], fog[2], ft)
    local hb = lerp(style.head[3], fog[3], ft)
    local er, eg, eb = style.eye[1], style.eye[2], style.eye[3]
    if flash_t > 0 then
        br, bg, bb = lerp(br, 1, 0.75), lerp(bg, 1, 0.75), lerp(bb, 1, 0.75)
        hr, hg, hb = 1, 1, 1
    end
    local y0 = sy + bob_y
    if kind == "barrel" then
        d.rect(sx, y0, sw, sh, br, bg, bb, 1.0)
        d.rect(sx, y0 + sh * 0.12, sw, sh * 0.10, er, eg, eb, 1.0)
        d.rect(sx, y0 + sh * 0.44, sw, sh * 0.16, hr, hg, hb, 1.0)
        d.rect(sx, y0 + sh * 0.80, sw, sh * 0.10, er, eg, eb, 1.0)
    elseif kind == "medkit" then
        d.rect(sx, y0, sw, sh, br, bg, bb, 1.0)
        d.rect(sx + sw * 0.38, y0 + sh * 0.18, sw * 0.24, sh * 0.64, hr, hg, hb, 1.0)
        d.rect(sx + sw * 0.18, y0 + sh * 0.38, sw * 0.64, sh * 0.24, hr, hg, hb, 1.0)
    elseif kind == "key_blue" or kind == "key_yellow" or kind == "key_red" then
        d.rect(sx, y0, sw, sh, br, bg, bb, 1.0)
        d.rect(sx + sw * 0.12, y0 + sh * 0.18, sw * 0.76, sh * 0.24, hr, hg, hb, 1.0)
        d.rect(sx + sw * 0.16, y0 + sh * 0.58, sw * 0.42, sh * 0.20, er, eg, eb, 1.0)
    elseif kind == "proj_acid" or kind == "proj_plasma" or kind == "proj_boss"
        or kind == "fx_boom" or kind == "fx_spark" or kind == "fx_acid" or kind == "fx_plasma"
    then
        d.rect(sx, y0, sw, sh, br, bg, bb, 0.88)
        d.rect(sx + sw * 0.22, y0 + sh * 0.22, sw * 0.56, sh * 0.56, hr, hg, hb, 0.96)
    elseif kind == "ammo_pistol" or kind == "ammo_shells" or kind == "ammo_cells"
        or kind == "armor" or kind == "weapon_shotgun" or kind == "weapon_plasma"
    then
        d.rect(sx, y0 + sh * 0.22, sw, sh * 0.78, br, bg, bb, 1.0)
        d.rect(sx + sw * 0.14, y0, sw * 0.72, sh * 0.36, hr, hg, hb, 1.0)
        d.rect(sx + sw * 0.30, y0 + sh * 0.52, sw * 0.40, sh * 0.22, er, eg, eb, 1.0)
    else
        -- Humanoid mutant / spitter / brute / boss silhouette.
        d.rect(sx + sw * 0.16, y0 + sh * 0.30, sw * 0.68, sh * 0.46, br, bg, bb, 1.0)
        d.rect(sx + sw * 0.04, y0 + sh * 0.34, sw * 0.16, sh * 0.34, br * 0.85, bg * 0.85, bb * 0.85, 1.0)
        d.rect(sx + sw * 0.80, y0 + sh * 0.34, sw * 0.16, sh * 0.34, br * 0.85, bg * 0.85, bb * 0.85, 1.0)
        d.rect(sx + sw * 0.24, y0 + sh * 0.74, sw * 0.20, sh * 0.26, br * 0.65, bg * 0.65, bb * 0.65, 1.0)
        d.rect(sx + sw * 0.56, y0 + sh * 0.74, sw * 0.20, sh * 0.26, br * 0.65, bg * 0.65, bb * 0.65, 1.0)
        d.rect(sx + sw * 0.26, y0 + sh * 0.02, sw * 0.48, sh * 0.28, hr, hg, hb, 1.0)
        d.rect(sx + sw * 0.34, y0 + sh * 0.12, sw * 0.10, sh * 0.07, er, eg, eb, 1.0)
        d.rect(sx + sw * 0.56, y0 + sh * 0.12, sw * 0.10, sh * 0.07, er, eg, eb, 1.0)
    end
end

local function draw_clipped_sprite_strips(d, style, sx, sy, sw, sh, start_c, end_c, col_w, vx, zbuf, ty, fog, flash_t, bob_y)
    local ft = clamp((ty - 1.5) / 14.5, 0.0, 0.72)
    local br = lerp(style.body[1], fog[1], ft)
    local bg = lerp(style.body[2], fog[2], ft)
    local bb = lerp(style.body[3], fog[3], ft)
    local hr = lerp(style.head[1], fog[1], ft)
    local hg = lerp(style.head[2], fog[2], ft)
    local hb = lerp(style.head[3], fog[3], ft)
    if flash_t > 0 then
        br, bg, bb = lerp(br, 1, 0.75), lerp(bg, 1, 0.75), lerp(bb, 1, 0.75)
        hr, hg, hb = 1, 1, 1
    end
    local span = math.max(1, end_c - start_c + 1)
    local step = math.max(1, math.ceil(span / 14))
    local drawn = 0
    for c = start_c, end_c, step do
        if ty < zbuf[c] and d.can_draw(2) then
            local cx = vx + (c - 1) * col_w
            local u = (cx + col_w * 0.5 - sx) / math.max(1, sw)
            if u >= 0.0 and u <= 1.0 then
                local w = math.min(col_w * step + 0.5, sx + sw - cx)
                if w > 0 then
                    if u >= 0.25 and u <= 0.75 then
                        d.rect(cx, sy + bob_y, w, sh * 0.30, hr, hg, hb, 1.0)
                    end
                    d.rect(cx, sy + bob_y + sh * 0.28, w, sh * 0.72, br, bg, bb, 1.0)
                    drawn = drawn + 1
                end
            end
        end
    end
    return drawn > 0
end

local function draw_sprites(d, state, sprites, vx, vy, vw, vh, zbuf, col_w, shake_y)
    local px, py = state.player.x, state.player.y
    local dir_x = math.cos(state.player.angle)
    local dir_y = math.sin(state.player.angle)
    local plane_x = -dir_y * raycaster.FOV
    local plane_y = dir_x * raycaster.FOV
    local inv_det = 1.0 / (plane_x * dir_y - dir_x * plane_y)

    local list = {}
    for i = 1, #sprites do
        local s = sprites[i]
        local dx = s.x - px
        local dy = s.y - py
        list[#list + 1] = { sprite = s, dist2 = dx * dx + dy * dy, dx = dx, dy = dy }
    end
    table.sort(list, function(a, b) return a.dist2 > b.dist2 end)

    local stats_drawn = 0
    local stats_culled = 0
    for i = 1, #list do
        local item = list[i]
        local s = item.sprite
        local style = SPRITE_STYLE[s.kind] or SPRITE_STYLE.mutant

        local tx = inv_det * (dir_y * item.dx - dir_x * item.dy)
        local ty = inv_det * (-plane_y * item.dx + plane_x * item.dy)
        if ty > 0.22 and ty < raycaster.MAX_DIST and d.can_draw(4) then
            local screen_cx = vx + vw * 0.5 * (1.0 + tx / ty)
            local base_size = math.abs(vh / ty)
            local sw = base_size * (s.scale or style.w)
            local sh = base_size * (s.scale or style.h)
            local y_offset = (s.z or 0.0) * base_size
            local sx = screen_cx - sw * 0.5
            local sy = vy + vh * 0.5 - sh * 0.5 + base_size * (0.48 - (s.z or 0.0) * 0.5) - sh * 0.45 + shake_y - y_offset
            if s.kind == "proj_acid" or s.kind == "proj_plasma" or s.kind == "proj_boss"
                or s.kind == "fx_boom" or s.kind == "fx_spark" or s.kind == "fx_acid" or s.kind == "fx_plasma"
            then
                sy = vy + vh * 0.5 - sh * 0.5 + shake_y - y_offset
            end

            local start_c = clamp(math.floor((sx - vx) / col_w) + 1, 1, raycaster.COLS)
            local end_c = clamp(math.floor((sx + sw - vx) / col_w) + 1, 1, raycaster.COLS)
            if sx + sw >= vx and sx <= vx + vw and end_c >= start_c then
                local visible_cols = 0
                local total_cols = end_c - start_c + 1
                for c = start_c, end_c do
                    if ty < zbuf[c] then
                        visible_cols = visible_cols + 1
                    end
                end
                if visible_cols == 0 then
                    stats_culled = stats_culled + 1
                else
                    local bob_y = 0
                    if s.bob then
                        bob_y = math.sin(state.time * 4.5 + s.x * 2.0) * math.min(8, sh * 0.08)
                    end
                    local flash_t = s.flash_timer or 0
                    local drew_tileset = false
                    if visible_cols == total_cols and style.tile and flash_t <= 0 and state.use_tileset ~= false then
                        drew_tileset = d.sprite(style.tile, sx, sy + bob_y, sw, sh)
                    end
                    if not drew_tileset then
                        if visible_cols == total_cols then
                            draw_vector_sprite(d, s.kind, style, sx, sy, sw, sh, state.level.fog, ty, flash_t, bob_y)
                        else
                            draw_clipped_sprite_strips(
                                d, style, sx, sy, sw, sh, start_c, end_c,
                                col_w, vx, zbuf, ty, state.level.fog, flash_t, bob_y
                            )
                        end
                    end
                    -- Optional boss/damaged enemy micro health bar.
                    if s.hp and s.max_hp and s.hp < s.max_hp and s.kind ~= "boss" and d.can_draw(2) then
                        local bw = math.max(12, sw * 0.72)
                        local bx = screen_cx - bw * 0.5
                        local by = math.max(vy + 4, sy - 8)
                        d.rect(bx, by, bw, 4, 0.12, 0.06, 0.06, 0.9)
                        d.rect(bx + 1, by + 1, (bw - 2) * clamp(s.hp / s.max_hp, 0, 1), 2, 0.95, 0.22, 0.18, 1.0)
                    end
                    stats_drawn = stats_drawn + 1
                end
            else
                stats_culled = stats_culled + 1
            end
        else
            stats_culled = stats_culled + 1
        end
    end
    return stats_drawn, stats_culled
end

function raycaster.render(ctx, state, vx, vy, vw, vh, max_prims)
    local budget = max_prims or raycaster.MAX_PRIMS
    local stats = {
        primitives = 0,
        wall_slices = 0,
        sprites_drawn = 0,
        sprites_culled = 0,
        budget_clamped = false,
        zbuffer = {},
    }
    local d = make_drawer(ctx, stats, budget)
    local level = state.level
    local shake_x = state.shake_x or 0
    local shake_y = state.shake_y or 0

    draw_background(d, level, vx, vy, vw, vh)

    local dir_x = math.cos(state.player.angle)
    local dir_y = math.sin(state.player.angle)
    local plane_x = -dir_y * raycaster.FOV
    local plane_y = dir_x * raycaster.FOV
    local col_w = vw / raycaster.COLS
    local zbuf = stats.zbuffer

    for col = 1, raycaster.COLS do
        local cam_x = (2.0 * (col - 0.5) / raycaster.COLS) - 1.0
        local rdx = dir_x + plane_x * cam_x
        local rdy = dir_y + plane_y * cam_x
        local dist, tile, side, u = cast_single_ray(level, state.player.x, state.player.y, rdx, rdy)
        zbuf[col] = dist
        local col_x = vx + (col - 1) * col_w + shake_x
        draw_wall_column(d, level, col_x, col_w, vy, vh, dist, tile, side, u, state.time, shake_y)
        stats.wall_slices = stats.wall_slices + 1
    end

    local sprites = {}
    for i = 1, #state.barrels do
        local b = state.barrels[i]
        if b.alive then
            sprites[#sprites + 1] = { kind = "barrel", x = b.x, y = b.y, flash_timer = b.flash }
        end
    end
    for i = 1, #state.pickups do
        local p = state.pickups[i]
        if p.alive then
            sprites[#sprites + 1] = { kind = p.kind, x = p.x, y = p.y, bob = true }
        end
    end
    for i = 1, #state.enemies do
        local e = state.enemies[i]
        if e.alive then
            sprites[#sprites + 1] = {
                kind = e.kind,
                x = e.x,
                y = e.y,
                hp = e.hp,
                max_hp = e.max_hp,
                flash_timer = e.flash,
            }
        end
    end
    for i = 1, #state.projectiles do
        local pr = state.projectiles[i]
        if pr.alive then
            sprites[#sprites + 1] = { kind = pr.kind, x = pr.x, y = pr.y, z = 0.08 }
        end
    end
    for i = 1, #state.particles do
        local pt = state.particles[i]
        sprites[#sprites + 1] = { kind = pt.kind, x = pt.x, y = pt.y, z = pt.z, scale = pt.scale }
    end

    stats.sprites_drawn, stats.sprites_culled = draw_sprites(d, state, sprites, vx, vy, vw, vh, zbuf, col_w, shake_y)
    return stats
end

return raycaster
