-- Original level layouts and validation helpers for Mini DOOM: Purifier Protocol.
-- Licensed under CC-BY-SA-3.0 as part of Cataclysm: Cleanwater Bomb.
-- Tile legend:
--   0 = floor          1 = steel wall     2 = hazard wall    3 = bio-lab wall
--   4 = reactor wall   5 = sliding door   6 = blue door      7 = yellow door
--   8 = red door       9 = secret wall   10 = exit airlock

local maps = {}

maps.TILE_FLOOR = 0
maps.TILE_STEEL = 1
maps.TILE_HAZARD = 2
maps.TILE_LAB = 3
maps.TILE_REACTOR = 4
maps.TILE_DOOR = 5
maps.TILE_DOOR_BLUE = 6
maps.TILE_DOOR_YELLOW = 7
maps.TILE_DOOR_RED = 8
maps.TILE_SECRET = 9
maps.TILE_EXIT = 10

local CHAR_TO_TILE = {
    ["."] = maps.TILE_FLOOR,
    ["#"] = maps.TILE_STEEL,
    ["="] = maps.TILE_HAZARD,
    ["+"] = maps.TILE_LAB,
    ["R"] = maps.TILE_REACTOR,
    ["D"] = maps.TILE_DOOR,
    ["B"] = maps.TILE_DOOR_BLUE,
    ["Y"] = maps.TILE_DOOR_YELLOW,
    ["K"] = maps.TILE_DOOR_RED,
    ["S"] = maps.TILE_SECRET,
    ["X"] = maps.TILE_EXIT,
}

local LEVEL_DEFS = {
    {
        id = "shelter_corridor",
        name = "E1M1: SHELTER CORRIDOR",
        subtitle = "Secure the blue keycard and reach the airlock",
        theme = "shelter",
        spawn = { x = 2.5, y = 2.5, angle = 0.0 },
        fog = { 0.07, 0.09, 0.13 },
        ceil = {
            { 0.08, 0.10, 0.15 },
            { 0.06, 0.08, 0.12 },
            { 0.04, 0.05, 0.09 },
            { 0.03, 0.04, 0.06 },
        },
        floor = {
            { 0.05, 0.05, 0.07 },
            { 0.08, 0.08, 0.10 },
            { 0.12, 0.12, 0.14 },
            { 0.17, 0.16, 0.18 },
            { 0.22, 0.20, 0.22 },
        },
        grid = {
            "####################",
            "#.......=..#.......#",
            "#.......=..#...=...#",
            "#...##..D..#.......#",
            "#...##..=..S...#...#",
            "#.......#..#...#...#",
            "###D#####..##D######",
            "#.......#..........#",
            "#..==...#..==..==..#",
            "#.......D..........#",
            "#.......#..==..==..#",
            "#..=....#..........#",
            "######B#####D#######",
            "#..........#.......#",
            "#...====...#..==...#",
            "#..........D.......#",
            "#..........#...X...#",
            "####################",
        },
        enemies = {
            { kind = "mutant", x = 6.5, y = 2.5 },
            { kind = "mutant", x = 9.5, y = 4.5 },
            { kind = "mutant", x = 15.5, y = 7.5 },
            { kind = "spitter", x = 17.5, y = 9.5 },
            { kind = "mutant", x = 5.5, y = 10.5 },
            { kind = "spitter", x = 2.5, y = 11.0 },
            { kind = "brute", x = 8.5, y = 15.5 },
            { kind = "mutant", x = 15.5, y = 15.5 },
        },
        barrels = {
            { x = 5.5, y = 2.5 },
            { x = 13.5, y = 8.5 },
            { x = 13.5, y = 10.5 },
            { x = 4.5, y = 13.5 },
        },
        pickups = {
            { kind = "ammo_pistol", x = 4.5, y = 1.5 },
            { kind = "medkit", x = 1.5, y = 5.5 },
            { kind = "weapon_shotgun", x = 14.5, y = 2.5 },
            { kind = "ammo_shells", x = 16.5, y = 2.5 },
            { kind = "armor", x = 17.5, y = 5.5 },
            { kind = "key_blue", x = 2.5, y = 9.5 },
            { kind = "ammo_shells", x = 6.5, y = 8.5 },
            { kind = "medkit", x = 17.5, y = 11.5 },
            { kind = "ammo_pistol", x = 2.5, y = 15.5 },
            { kind = "armor", x = 13.5, y = 13.5 },
            { kind = "medkit", x = 16.5, y = 13.5 },
        },
    },
    {
        id = "biolab_sector",
        name = "E1M2: BIO-RESEARCH LAB",
        subtitle = "Recover blue and yellow keycards inside containment",
        theme = "lab",
        spawn = { x = 2.5, y = 2.5, angle = 0.0 },
        fog = { 0.04, 0.11, 0.10 },
        ceil = {
            { 0.06, 0.14, 0.13 },
            { 0.04, 0.11, 0.10 },
            { 0.03, 0.08, 0.08 },
            { 0.02, 0.05, 0.06 },
        },
        floor = {
            { 0.04, 0.08, 0.08 },
            { 0.07, 0.12, 0.12 },
            { 0.11, 0.16, 0.16 },
            { 0.16, 0.21, 0.20 },
            { 0.21, 0.26, 0.25 },
        },
        grid = {
            "++++++++++++++++++++++",
            "+.....+........+.....+",
            "+..=..+..+..+..+..=..+",
            "+.....D..+..+..D.....+",
            "+.....+........+.....+",
            "+++D++++++B+++++++D+++",
            "+......+......+......+",
            "+..++..+..==..+..++..+",
            "+......D......D......+",
            "+..++..S..==..+..++..+",
            "+......+......+......+",
            "++++++Y++++D+++++D++++",
            "+........+....+......+",
            "+..===...+....+..==..+",
            "+........+....+......+",
            "+...=....D....D......+",
            "+........+....+..X...+",
            "+........+....+......+",
            "++++++++++++++++++++++",
        },
        enemies = {
            { kind = "mutant", x = 8.5, y = 2.5 },
            { kind = "spitter", x = 13.5, y = 2.5 },
            { kind = "mutant", x = 17.5, y = 1.5 },
            { kind = "spitter", x = 1.5, y = 8.5 },
            { kind = "brute", x = 10.5, y = 6.5 },
            { kind = "spitter", x = 19.5, y = 8.5 },
            { kind = "mutant", x = 16.5, y = 8.5 },
            { kind = "brute", x = 4.5, y = 14.5 },
            { kind = "spitter", x = 7.5, y = 16.5 },
            { kind = "mutant", x = 11.5, y = 15.5 },
            { kind = "brute", x = 16.5, y = 14.5 },
        },
        barrels = {
            { x = 9.5, y = 4.5 },
            { x = 12.5, y = 4.5 },
            { x = 10.5, y = 8.5 },
            { x = 5.5, y = 12.5 },
            { x = 17.5, y = 12.5 },
        },
        pickups = {
            { kind = "weapon_shotgun", x = 4.5, y = 1.5 },
            { kind = "ammo_shells", x = 4.5, y = 4.5 },
            { kind = "key_blue", x = 19.5, y = 1.5 },
            { kind = "weapon_plasma", x = 9.5, y = 9.5 },
            { kind = "ammo_cells", x = 12.5, y = 9.5 },
            { kind = "key_yellow", x = 19.5, y = 10.0 },
            { kind = "armor", x = 2.5, y = 6.5 },
            { kind = "medkit", x = 16.5, y = 6.5 },
            { kind = "medkit", x = 2.5, y = 16.5 },
            { kind = "ammo_cells", x = 6.5, y = 16.5 },
            { kind = "armor", x = 11.5, y = 13.5 },
            { kind = "ammo_shells", x = 16.5, y = 17.0 },
        },
    },
    {
        id = "reactor_core",
        name = "E1M3: PURIFIER REACTOR CORE",
        subtitle = "Destroy the Purifier Overlord to unlock the exit",
        theme = "reactor",
        spawn = { x = 2.5, y = 9.5, angle = 0.0 },
        fog = { 0.14, 0.05, 0.06 },
        ceil = {
            { 0.13, 0.05, 0.06 },
            { 0.10, 0.04, 0.05 },
            { 0.07, 0.03, 0.04 },
            { 0.05, 0.02, 0.03 },
        },
        floor = {
            { 0.06, 0.04, 0.05 },
            { 0.10, 0.06, 0.07 },
            { 0.15, 0.08, 0.08 },
            { 0.21, 0.11, 0.10 },
            { 0.27, 0.14, 0.12 },
        },
        grid = {
            "RRRRRRRRRRRRRRRRRRRRRR",
            "R......=......=......R",
            "R..RR..=......=..RR..R",
            "R..RR............RR..R",
            "R....................R",
            "R.....==......==.....R",
            "R.....==......==.....R",
            "R....................R",
            "R..RR............RR..K",
            "R......R..==..R......X",
            "R..RR............RR..K",
            "R....................R",
            "R.....==......==.....R",
            "R.....==......==.....R",
            "R....................R",
            "R..RR............RR..R",
            "R..RR..=......=..RR..R",
            "R......=..SS..=......R",
            "RRRRRRRRRRRRRRRRRRRRRR",
        },
        enemies = {
            { kind = "mutant", x = 8.5, y = 3.5 },
            { kind = "spitter", x = 13.5, y = 3.5 },
            { kind = "mutant", x = 8.5, y = 15.5 },
            { kind = "spitter", x = 13.5, y = 15.5 },
            { kind = "brute", x = 17.5, y = 4.5 },
            { kind = "brute", x = 17.5, y = 14.5 },
            { kind = "boss", x = 15.5, y = 9.5 },
        },
        barrels = {
            { x = 9.5, y = 6.5 },
            { x = 12.5, y = 6.5 },
            { x = 9.5, y = 12.5 },
            { x = 12.5, y = 12.5 },
        },
        pickups = {
            { kind = "weapon_shotgun", x = 2.5, y = 7.5 },
            { kind = "weapon_plasma", x = 2.5, y = 11.5 },
            { kind = "ammo_shells", x = 5.5, y = 3.5 },
            { kind = "ammo_cells", x = 16.5, y = 2.5 },
            { kind = "medkit", x = 1.5, y = 2.5 },
            { kind = "armor", x = 1.5, y = 16.5 },
            { kind = "ammo_cells", x = 16.5, y = 16.5 },
            { kind = "medkit", x = 19.5, y = 4.5 },
            { kind = "ammo_shells", x = 19.5, y = 14.5 },
            { kind = "medkit", x = 10.5, y = 2.5 },
            { kind = "armor", x = 10.5, y = 16.5 },
            { kind = "ammo_cells", x = 11.5, y = 16.5 },
        },
        boss_drops_key = "red",
    },
}

local function parse_grid(rows)
    local h = #rows
    local w = #rows[1]
    local tiles = {}
    local doors = {}
    local secrets_total = 0
    local exit_pos = nil

    for y = 1, h do
        local row = rows[y]
        assert(#row == w, "Map row width mismatch at row " .. y)
        local line = {}
        for x = 1, w do
            local ch = string.sub(row, x, x)
            local tile = CHAR_TO_TILE[ch]
            assert(tile ~= nil, "Unknown map tile char '" .. ch .. "' at " .. x .. "," .. y)
            line[x] = tile
            if tile == maps.TILE_DOOR or tile == maps.TILE_DOOR_BLUE
                or tile == maps.TILE_DOOR_YELLOW or tile == maps.TILE_DOOR_RED
                or tile == maps.TILE_SECRET
            then
                local key = x .. "," .. y
                doors[key] = {
                    x = x,
                    y = y,
                    tile = tile,
                    open = 0.0,
                    target = 0.0,
                    timer = 0.0,
                    discovered = (tile ~= maps.TILE_SECRET),
                }
                if tile == maps.TILE_SECRET then
                    secrets_total = secrets_total + 1
                end
            elseif tile == maps.TILE_EXIT then
                exit_pos = { x = x, y = y }
            end
        end
        tiles[y] = line
    end

    return {
        width = w,
        height = h,
        tiles = tiles,
        doors = doors,
        secrets_total = secrets_total,
        exit_pos = exit_pos,
    }
end

function maps.count()
    return #LEVEL_DEFS
end

function maps.load(index)
    local def = LEVEL_DEFS[index]
    assert(def ~= nil, "Invalid level index: " .. tostring(index))
    local parsed = parse_grid(def.grid)

    local enemies = {}
    for _, e in ipairs(def.enemies) do
        enemies[#enemies + 1] = {
            kind = e.kind,
            x = e.x,
            y = e.y,
        }
    end
    local barrels = {}
    for _, b in ipairs(def.barrels) do
        barrels[#barrels + 1] = { x = b.x, y = b.y }
    end
    local pickups = {}
    for _, p in ipairs(def.pickups) do
        pickups[#pickups + 1] = { kind = p.kind, x = p.x, y = p.y }
    end

    return {
        index = index,
        id = def.id,
        name = def.name,
        subtitle = def.subtitle,
        theme = def.theme,
        width = parsed.width,
        height = parsed.height,
        tiles = parsed.tiles,
        doors = parsed.doors,
        secrets_total = parsed.secrets_total,
        exit_pos = parsed.exit_pos,
        spawn = { x = def.spawn.x, y = def.spawn.y, angle = def.spawn.angle },
        fog = { def.fog[1], def.fog[2], def.fog[3] },
        ceil = def.ceil,
        floor = def.floor,
        enemies = enemies,
        barrels = barrels,
        pickups = pickups,
        boss_drops_key = def.boss_drops_key,
    }
end

function maps.tile_at(level, gx, gy)
    if gx < 1 or gy < 1 or gx > level.width or gy > level.height then
        return maps.TILE_STEEL
    end
    return level.tiles[gy][gx]
end

function maps.is_door_tile(tile)
    return tile == maps.TILE_DOOR
        or tile == maps.TILE_DOOR_BLUE
        or tile == maps.TILE_DOOR_YELLOW
        or tile == maps.TILE_DOOR_RED
        or tile == maps.TILE_SECRET
end

function maps.is_solid_wall(tile)
    return tile >= maps.TILE_STEEL and tile <= maps.TILE_REACTOR
end

function maps.is_passable_for_walk(level, gx, gy)
    local tile = maps.tile_at(level, gx, gy)
    if tile == maps.TILE_FLOOR or tile == maps.TILE_EXIT then
        return true
    end
    if maps.is_door_tile(tile) then
        local d = level.doors[gx .. "," .. gy]
        return d ~= nil and d.open >= 0.72
    end
    return false
end

function maps.required_key(tile)
    if tile == maps.TILE_DOOR_BLUE then return "blue" end
    if tile == maps.TILE_DOOR_YELLOW then return "yellow" end
    if tile == maps.TILE_DOOR_RED then return "red" end
    return nil
end

function maps.validate_level(index)
    local lvl = maps.load(index)
    -- Verify closed perimeter except exit airlock embedded in outer wall.
    for x = 1, lvl.width do
        local top = maps.tile_at(lvl, x, 1)
        local bot = maps.tile_at(lvl, x, lvl.height)
        if not maps.is_solid_wall(top) and top ~= maps.TILE_EXIT then
            return false, "open top perimeter at x=" .. x
        end
        if not maps.is_solid_wall(bot) and bot ~= maps.TILE_EXIT then
            return false, "open bottom perimeter at x=" .. x
        end
    end
    for y = 1, lvl.height do
        local left = maps.tile_at(lvl, 1, y)
        local right = maps.tile_at(lvl, lvl.width, y)
        if not maps.is_solid_wall(left) and left ~= maps.TILE_EXIT and not maps.is_door_tile(left) then
            return false, "open left perimeter at y=" .. y
        end
        if not maps.is_solid_wall(right) and right ~= maps.TILE_EXIT and not maps.is_door_tile(right) then
            return false, "open right perimeter at y=" .. y
        end
    end
    if not lvl.exit_pos then
        return false, "missing exit tile"
    end
    local sx, sy = math.floor(lvl.spawn.x) + 1, math.floor(lvl.spawn.y) + 1
    if maps.tile_at(lvl, sx, sy) ~= maps.TILE_FLOOR then
        return false, "spawn tile is not open floor"
    end

    -- BFS reachability across floor, doors, secret walls, and exit.
    local visited = {}
    local queue = { { sx, sy } }
    visited[sx .. "," .. sy] = true
    local head = 1
    local dirs = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }
    while head <= #queue do
        local cur = queue[head]
        head = head + 1
        for _, d in ipairs(dirs) do
            local nx, ny = cur[1] + d[1], cur[2] + d[2]
            local key = nx .. "," .. ny
            if nx >= 1 and ny >= 1 and nx <= lvl.width and ny <= lvl.height and not visited[key] then
                local t = maps.tile_at(lvl, nx, ny)
                if t == maps.TILE_FLOOR or t == maps.TILE_EXIT or maps.is_door_tile(t) then
                    visited[key] = true
                    queue[#queue + 1] = { nx, ny }
                end
            end
        end
    end

    local ex_key = lvl.exit_pos.x .. "," .. lvl.exit_pos.y
    if not visited[ex_key] then
        return false, "exit tile unreachable from spawn"
    end
    for _, p in ipairs(lvl.pickups) do
        local px, py = math.floor(p.x) + 1, math.floor(p.y) + 1
        if maps.tile_at(lvl, px, py) ~= maps.TILE_FLOOR then
            return false, "pickup inside solid tile: " .. p.kind .. " at " .. px .. "," .. py
        end
        if not visited[px .. "," .. py] then
            return false, "pickup unreachable: " .. p.kind
        end
    end
    for _, b in ipairs(lvl.barrels) do
        local bx, by = math.floor(b.x) + 1, math.floor(b.y) + 1
        if maps.tile_at(lvl, bx, by) ~= maps.TILE_FLOOR then
            return false, "barrel inside solid tile at " .. bx .. "," .. by
        end
        if not visited[bx .. "," .. by] then
            return false, "barrel unreachable at " .. bx .. "," .. by
        end
    end
    for _, e in ipairs(lvl.enemies) do
        local ex, ey = math.floor(e.x) + 1, math.floor(e.y) + 1
        if maps.tile_at(lvl, ex, ey) ~= maps.TILE_FLOOR then
            return false, "enemy inside solid tile: " .. e.kind
        end
        if not visited[ex .. "," .. ey] then
            return false, "enemy unreachable: " .. e.kind
        end
    end
    return true, nil
end

return maps
