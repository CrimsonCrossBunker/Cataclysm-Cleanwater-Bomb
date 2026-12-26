-- Entry point for the official bundled Mini DOOM: Purifier Protocol Mod.
-- Pure Lua Platform v1 (require("ccb")), CC-BY-SA-3.0.

local ccb = require("ccb")
local game = require("game")
local hud = require("hud")
local raycaster = require("raycaster")

local CONSOLE_ITEM_ID = "mini_doom_console"
local STATE_HIGH_SCORE = "mini_doom_high_score"
local STATE_BEST_LEVEL = "mini_doom_best_level"
local STATE_LAST_MORALE_TURN = "mini_doom_last_morale_turn"
local MORALE_COOLDOWN_TURNS = 1800

local function register_content()
    local console = ccb.content.Item {
        id = CONSOLE_ITEM_ID,
        name = ccb.content.text("purifier arcade terminal"),
        description = ccb.content.text(
            "A ruggedized handheld CRT terminal loaded with Purifier Protocol, a 60 FPS 2.5D raycasting mini-game. Playing does not advance turns."
        ),
        symbol = ";",
        color = "light_cyan",
    }
    console:mass_grams(420)
    console:volume_ml(350)
    console:price_cents(35000)
    console:material("plastic", 65)
    console:material("aluminum", 35)
    console:flag("ELECTRONIC")
    console:flag("CAN_USE_IN_DARK")
    console:on_use(
        "mini_doom_play",
        ccb.content.text("Play Mini DOOM"),
        ccb.content.text("Launch the 2.5D Purifier Protocol terminal game.")
    )
    ccb.content.add(console)

    local recipe = ccb.content.Recipe {
        id = CONSOLE_ITEM_ID,
        result = CONSOLE_ITEM_ID,
        category = "CC_ELECTRONIC",
        subcategory = "CSC_ELECTRONIC_OTHER",
        skill = "electronics",
        difficulty = 3,
        duration_moves = 12000,
        autolearn = true,
    }
    recipe:component_any { { id = "e_scrap", count = 2 } }
    recipe:component_any { { id = "power_supply", count = 1 } }
    recipe:component_any { { id = "amplifier", count = 1 } }
    recipe:component_any { { id = "plastic_chunk", count = 2 } }
    recipe:component_any { { id = "copper_wire", count = 1 } }
    recipe:tool_any { { id = "screwdriver", count = 1 } }
    recipe:tool_any { { id = "soldering_iron", count = 1 } }
    ccb.content.add(recipe)

    for _, spawn in ipairs({
        { "electronics", 2 },
        { "consumer_electronics", 3 },
        { "lab_dorm", 4 },
        { "shelter", 2 },
    }) do
        local group = ccb.content.ItemGroup { id = spawn[1], kind = "distribution" }
        group:item(CONSOLE_ITEM_ID, spawn[2])
        ccb.content.extend_item_group(group)
    end
end

local function build_input_from_canvas(ctx, top_actions, overlay_actions)
    local mouse = ctx:mouse()
    local turn_delta = 0.0
    -- Smooth horizontal steering when dragging right mouse button or hovering near viewport edges.
    if mouse.inside and mouse.right_down then
        local norm = ((mouse.x - hud.VIEW_W * 0.5) / (hud.VIEW_W * 0.5))
        if math.abs(norm) > 0.08 then
            turn_delta = norm * 1.4
        end
    end
    local weapon_slot = nil
    if ctx:key_pressed("1") then weapon_slot = 1
    elseif ctx:key_pressed("2") then weapon_slot = 2
    elseif ctx:key_pressed("3") then weapon_slot = 3 end

    return {
        forward = ctx:key_down("w") or ctx:key_down("up"),
        back = ctx:key_down("s") or ctx:key_down("down"),
        strafe_left = ctx:key_down("a"),
        strafe_right = ctx:key_down("d"),
        turn_left = ctx:key_down("left") or top_actions.turn_left,
        turn_right = ctx:key_down("right") or top_actions.turn_right,
        turn_delta = turn_delta,
        sprint = ctx:key_down("shift"),
        fire = ctx:key_down("space")
            or (mouse.inside and mouse.left_down and mouse.x < hud.WIDTH - 104 and mouse.y >= hud.VIEW_Y and mouse.y < hud.VIEW_Y + hud.VIEW_H)
            or top_actions.fire,
        use_pressed = ctx:key_pressed("e") or ctx:key_pressed("f") or top_actions.use,
        pause_pressed = ctx:key_pressed("escape") or top_actions.pause,
        map_pressed = ctx:key_pressed("tab") or top_actions.toggle_map,
        confirm_pressed = ctx:key_pressed("enter") or ctx:key_pressed("space") or overlay_actions.next_level,
        cycle_weapon = ctx:key_pressed("q"),
        weapon_slot = weapon_slot,
    }
end

local function grant_morale_reward(context, score, best_level, won)
    if not context or not context.character then
        return
    end
    local now_turn = 0
    local ok_time, pt = pcall(ccb.services.time.now)
    if ok_time and pt and type(pt.turn) == "number" then
        now_turn = pt.turn
    end
    local last_turn = ccb.state.character.get(STATE_LAST_MORALE_TURN, -MORALE_COOLDOWN_TURNS)
    if now_turn - last_turn < MORALE_COOLDOWN_TURNS then
        return
    end
    local bonus = won and 24 or 14
    local ok_id, morale_id = pcall(ccb.services.types.id, "morale", "morale_game")
    if ok_id and morale_id then
        pcall(ccb.services.morale.add, context.character, morale_id, bonus, 30, {
            duration = ccb.services.time.duration(90, "minute"),
            decay_start = ccb.services.time.duration(30, "minute"),
        })
        ccb.state.character.set(STATE_LAST_MORALE_TURN, now_turn)
        context:message(
            "Purifier Protocol cleared! Score: " .. score .. " (best sector " .. best_level .. "). You feel refreshed."
        )
    end
end

local function play_mini_doom(context)
    local prev_high = ccb.state.character.get(STATE_HIGH_SCORE, 0)
    local prev_best = ccb.state.character.get(STATE_BEST_LEVEL, 0)
    local reward_granted = false

    local state = game.new_state {
        high_score = prev_high,
        best_level = prev_best,
        use_tileset = true,
        sound_cb = function(id, variant, vol)
            pcall(ccb.services.sound.play, id, variant, vol)
        end,
        on_finish = function(score, best_level, won)
            if won or score >= 1500 then
                reward_granted = true
                grant_morale_reward(context, score, best_level, won)
            end
        end,
    }

    local available = ccb.presentation.canvas({
        title = "Mini DOOM: Purifier Protocol",
        width = hud.WIDTH,
        height = hud.HEIGHT,
        fps = 60,
        allow_quit = false,
    }, function(ctx)
        local dt = ctx.delta_ms / 1000.0
        state.last_stats = raycaster.render(
            ctx, state, hud.VIEW_X, hud.VIEW_Y, hud.VIEW_W, hud.VIEW_H, raycaster.MAX_PRIMS
        )
        if state.mode == "playing" then
            hud.draw_weapon_and_crosshair(ctx, state)
        end
        hud.draw_screen_fx(ctx, state)
        hud.draw_minimap(ctx, state)
        local bar_actions = hud.draw_top_and_bottom(ctx, state)
        local overlay_actions = hud.draw_overlays(ctx, state)

        if bar_actions.exit or overlay_actions.exit then
            ctx:close()
            return
        end
        if overlay_actions.start then
            game.start_new_run(state, overlay_actions.start)
            return
        end
        if overlay_actions.resume then
            state.mode = "playing"
            return
        end
        if overlay_actions.restart then
            game.start_new_run(state, state.level.index)
            return
        end

        local inp = build_input_from_canvas(ctx, bar_actions, overlay_actions)
        game.step(state, dt, inp)
    end)

    if state.high_score > prev_high then
        ccb.state.character.set(STATE_HIGH_SCORE, state.high_score)
    end
    if state.best_level > prev_best then
        ccb.state.character.set(STATE_BEST_LEVEL, state.best_level)
    end
    if not available and context then
        context:message("Mini DOOM requires a graphical tileset renderer.")
    elseif context and not reward_granted and state.score > 0 then
        context:message(
            "Mini DOOM session ended. Score: " .. state.score .. ", High score: " .. state.high_score .. "."
        )
    end
    return 0
end

ccb.runtime.handler("mini_doom_play", play_mini_doom, 1)
register_content()
