-- Domain EOC handlers: dda / eoc_random_encounters
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_banish_mansion_monsters
    local eoc_banish_self
    local eoc_haunting_spawn
    local eoc_spawn_mansion_monsters
    local eoc_spawn_mansion_monsters_near_player
    local eoc_nether_glass_yrax_encounter
    local eoc_remove_amigara_effect
    local eoc_teleport_test_other_do
    local eoc_variable_weight_volume_test1
    local eoc_hello_world_msg

    eoc_banish_mansion_monsters = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "SPELL_BANISH_MONSTERS_AROUND_MANSION_CENTER", false, { target = H.get_tripoint_var("actor", H.u(ctx), ctx, "mansion_centre") })
    H.eoc_cast_spell(H.u(ctx), "SPELL_BANISH_MANSION_CIVILIANS", false, { target = H.get_tripoint_var("actor", H.u(ctx), ctx, "mansion_centre") })
    return true
    end
    EOC["EOC_BANISH_MANSION_MONSTERS"] = eoc_banish_mansion_monsters

    eoc_banish_self = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "SPELL_BANISH_SELF", false, nil)
    return true
    end
    EOC["EOC_BANISH_SELF"] = eoc_banish_self

    EOC["EOC_BANISH_TARGET_MONSTER"] = function(ctx)
    do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "SPELL_BANISH_SELF", (cs and cs.kind == 'monster'), nil) end end
    return true
    end

    COND["EOC_BLANK_BODY_AVATAR_COPY"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_BLANK_BODY_AVATAR_COPY"] = function(ctx)
    if ctx:has_speaker() then
        if ((H.char_snap(H.u(ctx)) or {}).avatar == true) and services.random.native_probability((1), (50)) then
            do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "blank_body_avatar_copy_polymorph", (cs and cs.kind == 'monster'), { hit_self = true }) end end
        end
        return true
    end
    return false
    end

    COND["EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK"] = function(ctx)
        return (services.gameplay.mods.is_loaded("xedra_evolved")) == true
    end

    EOC["EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK"] = function(ctx)
    if services.gameplay.mods.is_loaded("xedra_evolved") then
        return true
    end
    return false
    end

    EOC["EOC_DAITYA_SPAWN_CLONES"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Devourer can spawn clones until it's hp goes too low.")), "debug")
    H.eoc_cast_spell(H.u(ctx), "CLONE_DAMAGE", false, nil)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_devourer_daitya_clone") or H.safe_id('monster_group', "mon_devourer_daitya_clone"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 1, max_radius = 3 }); 
    end end
    return true
    end

    COND["EOC_DEATH_SWITCH"] = function(ctx)
        return H.npc_allies_global(1) and (services.interaction.confirm(ctx:expand_text(services.translate("You have died.  Continue as one of your followers?"))) == true)
    end

    EOC["EOC_DEATH_SWITCH"] = function(ctx)
    if H.npc_allies_global(1) and (services.interaction.confirm(ctx:expand_text(services.translate("You have died.  Continue as one of your followers?"))) == true) then
        services.npcs.open_control_menu()
        return true
    end
    return false
    end

    EOC["EOC_DEBUG_QUICK_SETUP"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("EOC_DEBUG_QUICK_SETUP is automatically executed when using quick setup.  Override it for custom functionality during quick setup.")), "neutral")
    return true
    end

    EOC["EOC_DEBUG_TELL_ME_TIME"] = function(ctx)
    H.set_var("global", nil, ctx, "TIME_TILL_SUNSET", (H.time_until_named("sunset", false) / 60))
    services.messages.add(ctx:expand_text(services.translate("Minutes remaining until sunset is <global_val:TIME_TILL_SUNSET>")), "good")
    H.set_var("global", nil, ctx, "TIME_TILL_NIGHT", (H.time_until_named("night_time", false) / 60))
    services.messages.add(ctx:expand_text(services.translate("Minutes remaining until night time is <global_val:TIME_TILL_NIGHT>")), "good")
    H.set_var("global", nil, ctx, "TIME_TILL_SUNRISE", (H.time_until_named("sunrise", false) / 60))
    services.messages.add(ctx:expand_text(services.translate("Minutes remaining until sunrise is <global_val:TIME_TILL_SUNRISE>")), "good")
    H.set_var("global", nil, ctx, "TIME_TILL_DAYTIME", (H.time_until_named("daylight_time", false) / 60))
    services.messages.add(ctx:expand_text(services.translate("Minutes remaining until daylight is <global_val:TIME_TILL_DAYTIME>")), "good")
    H.set_var("global", nil, ctx, "TIME_TILL_NOON", (H.time_until_named("noon", false) / 60))
    services.messages.add(ctx:expand_text(services.translate("Minutes remaining until noon is <global_val:TIME_TILL_NOON>")), "good")
    return true
    end

    EOC["EOC_DELETE_STARTER_MUTAGENS"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    EOC["EOC_DEVOURER_SPAWN_RAPTORS"] = function(ctx)
    H.set_var("context", nil, ctx, "raptor_spawn_lower", math.max((H.creature_effect_intensity(H.u(ctx), "grown_of_fuse") / 160), 1))
    H.set_var("context", nil, ctx, "raptor_spawn_upper", math.max((H.creature_effect_intensity(H.u(ctx), "grown_of_fuse") / 80), 1))
    services.messages.add(ctx:expand_text(services.translate("Devourer can spawn between <context_val:raptor_spawn_lower> and <context_val:raptor_spawn_upper> flesh raptors.")), "debug")
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_spawn_raptor") or H.safe_id('monster_group', "mon_spawn_raptor"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_float((ctx:get_number("raptor_spawn_lower") or 0), (ctx:get_number("raptor_spawn_upper") or 0))), min_radius = 1, max_radius = 3 }); 
    end end
    return true
    end

    COND["EOC_DIVING_INTO_WATER_CHECK"] = function(ctx)
        return H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true
    end

    EOC["EOC_DIVING_INTO_WATER_CHECK"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true then
        if (H.has_effect(H.u(ctx), "spores")) and services.random.native_probability((1), (10)) then
            services.messages.add(ctx:expand_text(services.translate("You scrub your body extensively, and spores are finally gone.")), "good")
            do local _eg = H.safe_id('effect', "spores"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        if H.has_effect(H.u(ctx), "boomered") then
            services.messages.add(ctx:expand_text(services.translate("You wash the bile from your face.")), "good")
            do local _eg = H.safe_id('effect', "boomered"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        if H.has_effect(H.u(ctx), "corroding") then
            services.messages.add(ctx:expand_text(services.translate("You wash the acid from your body.")), "good")
            do local _eg = H.safe_id('effect', "corroding"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        return true
    end
    return false
    end

    EOC["EOC_FERAL_ARMUS_TAKE_ARMUS"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_mon_feral_serum_user_armus", 86400, nil, nil, nil)
    return true
    end

    COND["EOC_FLEE"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FLEE"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.set_char_val_extra(H.u(ctx), "morale", (H.char_val_extra(H.u(ctx), "morale") + 15), "-=")
        H.set_char_val_extra(H.u(ctx), "anger", (H.char_val_extra(H.u(ctx), "anger") + 15), "-=")
        return true
    end
    return false
    end

    COND["EOC_FLEE_STRONG"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FLEE_STRONG"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.set_char_val_extra(H.u(ctx), "morale", (H.char_val_extra(H.u(ctx), "morale") + 25), "-=")
        H.set_char_val_extra(H.u(ctx), "anger", (H.char_val_extra(H.u(ctx), "anger") + 25), "-=")
        return true
    end
    return false
    end

    COND["EOC_FLEE_WEAK"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FLEE_WEAK"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.set_char_val_extra(H.u(ctx), "morale", (H.char_val_extra(H.u(ctx), "morale") + 5), "-=")
        H.set_char_val_extra(H.u(ctx), "anger", (H.char_val_extra(H.u(ctx), "anger") + 5), "-=")
        return true
    end
    return false
    end

    COND["EOC_HAUNTING"] = function(ctx)
        return (H.global_var_num("XEDRA_OFFICER_STATUS") == 1) or (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["EOC_HAUNTING"] = function(ctx)
    if (H.global_var_num("XEDRA_OFFICER_STATUS") == 1) or (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        H.set_var("global", nil, ctx, "XEDRA_OFFICER_STATUS", 0)
        services.messages.add(ctx:expand_text(services.translate("The sound of footsteps fade.  It's no longer tracking you.")), "good")
        return true
    else
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_XEDRA_soldier") or H.safe_id('monster_group', "mon_XEDRA_soldier"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(2, 3)), min_radius = 4, max_radius = 10, lifespan = { minimum = services.time.duration_from_turns(60), maximum = services.time.duration_from_turns(120) } }); 
        end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "MERC_LOC"); if _p then services.sound.emit(_p, 50, "speech", (services.snippets.native_random("<XEDRA_OFFICER>") or ''), false) end end
        do local _t = math.max(1, H.rand_int(30, 50)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HAUNTING", nil) end end
        return false
    end
    end

    eoc_haunting_spawn = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "MERC_LOC", nil, nil, nil, { min_radius = 25, max_radius = 45 }, nil, false, true, {  }, {  })
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_XEDRA_officer") or H.safe_id('monster_group', "mon_XEDRA_officer"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 1, max_radius = 2 }); 
        if not (_sr.ok and _sr.value and (_sr.value.spawned or 0) > 0) then eoc_haunting_spawn(H.sub_ctx(ctx)) end
    end end
    do local _p, _g = H.get_tripoint_var("global", nil, ctx, "MERC_LOC"), H.safe_id('terrain_furniture_transform', "merc_darkness_transform"); if _p and _g then services.world.transform_radius(_p, 20, _g, nil) end end
    do local _p, _g = H.get_tripoint_var("global", nil, ctx, "MERC_LOC"), H.safe_id('terrain_furniture_transform', "merc_darkness_transform_walls"); if _p and _g then services.world.transform_radius(_p, 20, _g, nil) end end
    return true
    end
    EOC["EOC_HAUNTING_SPAWN"] = eoc_haunting_spawn

    EOC["EOC_HAUNTING_STOP"] = function(ctx)
    H.set_var("global", nil, ctx, "XEDRA_OFFICER_STATUS", 1)
    return true
    end

    COND["EOC_HURT_WEAVER"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_HURT_WEAVER"] = function(ctx)
    if ctx:has_speaker() then
        if (H.char_snap(H.u(ctx)) or {}).avatar == true then
            services.messages.add(ctx:expand_text(services.translate("The limb shatters like a pane of glass!")), "good")
            do local _cs = H.creature_snap(H.npc(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 36, nil); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "_EOC_HURT_WEAVER" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
        end
        return true
    end
    return false
    end

    EOC["EOC_MAGIC_CASCADE"] = function(ctx)
    if services.random.native_probability(1, (4)) then
        H.eoc_cast_spell(H.u(ctx), "MAGIC_CASCADE", false, nil)
    else
        H.eoc_cast_spell(H.u(ctx), "MAGIC_CASCADE", false, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MAGIC_CASCADE", nil) end end
    end
    return true
    end

    EOC["EOC_NEMESIS_DIED"] = function(ctx)
    H.set_var("global", nil, ctx, "Nemesis_iteration", (H.global_var_num("Nemesis_iteration")) + (1))
    return true
    end

    COND["EOC_NL_PHASE_GOO_PHASED_FAULT"] = function(ctx)
        return (services.random.native_probability(1, (4))) == true
    end

    EOC["EOC_NL_PHASE_GOO_PHASED_FAULT"] = function(ctx)
    if services.random.native_probability(1, (4)) then
        do local _g = H.safe_id('fault', "fault_nl_phase_goo"); if H.npc(ctx) and _g then services.items.set_fault(H.npc(ctx), _g, { force = true, message = true }) end end
        return true
    end
    return false
    end

    eoc_spawn_mansion_monsters = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_MANSION_ARMORED"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 0, max_radius = 18, indoor_only = true }); 
    end end
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_MANSION_START"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 15, min_radius = 0, max_radius = 36, indoor_only = true }); 
    end end
    return true
    end
    EOC["EOC_SPAWN_MANSION_MONSTERS"] = eoc_spawn_mansion_monsters

    eoc_spawn_mansion_monsters_near_player = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mansion_boarded_t2d_start", 1) end)()) and (services.random.native_int(0, H.round_half_away(2)) == 0) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_zombie_resort_dancer") or H.safe_id('monster_group', "mon_zombie_resort_dancer"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor((1 + services.random.native_int(0, H.round_half_away(1)))), min_radius = 3, max_radius = 5 }); 
        end end
        ccb.presentation.notice(ctx:expand_text(services.translate("What was that sound?")))
    end
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mansion_boarded_t2_start", 1) end)()) and (services.random.native_int(0, H.round_half_away(1)) == 0) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_SCENARIO_PANICROOM"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor((1 + services.random.native_int(0, H.round_half_away(1)))), max_radius = 2 }); 
        end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Is there someone else in here?")))
    end
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_MANSION_PURSUERS"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 5, min_radius = 10, max_radius = 16, indoor_only = true }); 
    end end
    return true
    end
    EOC["EOC_SPAWN_MANSION_MONSTERS_NEAR_PLAYER"] = eoc_spawn_mansion_monsters_near_player

    COND["EOC_STAR_VAMPIRE_COILING_DRINK_BLOOD"] = function(ctx)
        return (ctx:get_number("damage") or 0) > 0
    end

    EOC["EOC_STAR_VAMPIRE_COILING_DRINK_BLOOD"] = function(ctx)
    if (ctx:get_number("damage") or 0) > 0 then
        H.set_var("context", nil, ctx, "star_vampire_amount_drained", services.random.native_float(125, 325))
        return true
    end
    return false
    end

    COND["EOC_STAR_VAMPIRE_FANGED_DRINK_BLOOD"] = function(ctx)
        return (ctx:get_number("damage") or 0) > 0
    end

    EOC["EOC_STAR_VAMPIRE_FANGED_DRINK_BLOOD"] = function(ctx)
    if (ctx:get_number("damage") or 0) > 0 then
        H.set_var("context", nil, ctx, "star_vampire_amount_drained", services.random.native_float(250, 650))
        return true
    end
    return false
    end

    EOC["EOC_YUGG_DEATH"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "death_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do
        local switch_val = services.random.native_int(0, H.round_half_away(4))
        if switch_val == 0 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "black_glass_shard"); if _p and _g then services.world.spawn_item(_p, _g, math.floor(services.random.native_int(750, 2250))) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature quickly begins to darken and turn translucent, shattering like glass soon after.")), "info")
            end
        elseif switch_val == 1 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_rubber"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature's skin turns darker and it falls limp like a pool noodle.")), "info")
            end
        elseif switch_val == 2 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_mutflesh"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature seems to lose all detail and falls limply on the ground with a wet thud.")), "info")
            end
        elseif switch_val == 3 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_jade"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature seems to stiffen as it skins seems to harden and take a form not dissimilar to stone.")), "info")
            end
        elseif switch_val == 4 then
            if H.npc(ctx) then services.characters.emit(H.npc(ctx), "emit_fog_plume", 1) end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it falls to the ground, strands of fog seem to tear away from the corpse.  The giant worm dissolves in the air in front of your eyes.")), "info")
            end
        end
    end
    return true
    end

    EOC["EOC_ZOMBIE_SUMMONER_SUMMON_HORDES"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "effect_zombie_summoner_increase_power", 900, nil, nil, nil)
    H.set_var("context", nil, ctx, "summon_effect", (200 + (H.creature_effect_intensity(H.npc(ctx), "effect_zombie_summoner_increase_power") * 50)))
    services.messages.add(ctx:expand_text(services.translate("Summoning power is <context_val:summon_effect>.")), "debug")
    H.eoc_loc_var(H.u(ctx), ctx, "context", "zombie_horde_target", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("context", nil, ctx, "zombie_horde_target"); if _p then services.hordes.broadcast_signal(_p, math.floor((ctx:get_number("summon_effect") or 0))) end end
    return true
    end

    COND["EOC_absence_capture_attack"] = function(ctx)
        return ((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, (H.char_snap(H.npc(ctx)) or {}).creature.position; if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) > 3
    end

    EOC["EOC_absence_capture_attack"] = function(ctx)
    if ((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, (H.char_snap(H.npc(ctx)) or {}).creature.position; if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) > 3 then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "portal_cage", nil, nil, nil, nil, nil, false, true, {  }, {  })
        do local _p, _g = H.get_tripoint_var("global", nil, ctx, "portal_cage"), H.safe_id('terrain_furniture_transform', "portal_cage_transform"); if _p and _g then services.world.transform_radius(_p, 2, _g, nil) end end
        do local _p, _g = H.get_tripoint_var("global", nil, ctx, "portal_cage"), H.safe_id('terrain_furniture_transform', "portal_cage_revert_transform"); if _p and _g then services.world.transform_radius(_p, 2, _g, { delay = services.time.duration_from_turns(H.rand_int(3, 5)) }) end end
        services.messages.add(ctx:expand_text(services.translate("All the empty space around you is suddenly even emptier than should be possible.")), "neutral")
        return true
    else
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_shifting_mass_attack"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_PORTAL_TELEPORT_STUCK_START"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_PORTAL_INCORPOREAL"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        services.messages.add(ctx:expand_text(services.translate("For an instant you feel the absence's hunger upon you.")), "neutral")
        return false
    end
    end

    EOC["EOC_can_see_location_test"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "pos") and 1 or 0)) then
        if (function() local p = H.get_tripoint_var("context", nil, ctx, "pos"); return H.u(ctx) ~= nil and p ~= nil and services.characters.can_see_location(H.u(ctx), p).value == true end)() then
            services.messages.add(ctx:expand_text(services.translate("You can see <context_val:pos>.")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You can't see <context_val:pos>.")), "neutral")
        end
        do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_can_see_location_test_nest" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    COND["EOC_can_see_location_test_nest"] = function(ctx)
        return ((function() local p = H.get_tripoint_var("context", nil, ctx, "pos"); return H.u(ctx) ~= nil and p ~= nil and services.characters.can_see_location(H.u(ctx), p).value == true end)()) == true
    end

    EOC["EOC_can_see_location_test_nest"] = function(ctx)
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "pos"); return H.u(ctx) ~= nil and p ~= nil and services.characters.can_see_location(H.u(ctx), p).value == true end)() then
        services.messages.add(ctx:expand_text(services.translate("<u_name> can see <context_val:pos>.")), "neutral")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("<u_name> can't see <context_val:pos>.")), "neutral")
        return false
    end
    end

    EOC["EOC_conjure_memories"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_memory") or H.safe_id('monster_group', "mon_memory"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 10, hallucinations = 10, outdoor_only = false, lifespan = { minimum = services.time.duration_from_turns(5), maximum = services.time.duration_from_turns(30) } }); 
        if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("A flickering silhouette appears nearby.")), 'warning') end
    end end
    return true
    end

    EOC["EOC_crazy_cataclysm_benadryl"] = function(ctx)
    return true
    end

    COND["EOC_discover_zomborg"] = function(ctx)
        return (H.mons_nearby(H.u(ctx), { "mon_zomborg" }, 60, nil) >= 1) and (not (H.truthy((H.var_exists("global", nil, ctx, "dialogue_exodii_seen_zomborg") and 1 or 0))))
    end

    EOC["EOC_discover_zomborg"] = function(ctx)
    if (H.mons_nearby(H.u(ctx), { "mon_zomborg" }, 60, nil) >= 1) and (not (H.truthy((H.var_exists("global", nil, ctx, "dialogue_exodii_seen_zomborg") and 1 or 0)))) then
        H.set_var("actor", H.u(ctx), ctx, "dialogue_exodii_seen_zomborg", "yes")
        return true
    end
    return false
    end

    COND["EOC_event_character_dies_test"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DEBUG_PREVENT_DEATH") == 1
    end

    EOC["EOC_event_character_dies_test"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DEBUG_PREVENT_DEATH") == 1 then
        if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
        return true
    end
    return false
    end

    EOC["EOC_foreach_test"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("[foreach_test]id of flags")), "neutral")
    do
        local _arr = {}; local _pg = services.registry.list("json_flag", { limit = 5000 }); if _pg and _pg.items then for _, e in ipairs(_pg.items) do table.insert(_arr, e.id and e.id.value or tostring(e)) end end
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            services.messages.add(ctx:expand_text(services.translate("<context_val:id>")), "neutral")
        end
    end
    services.messages.add(ctx:expand_text(services.translate("[foreach_test]item group")), "neutral")
    do
        local _arr = {}; local _g = H.safe_id('item_group', "forest"); if _g then for _, e in ipairs(services.items.possible_from_group(_g) or {}) do table.insert(_arr, e.value or tostring(e)) end end
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            services.messages.add(ctx:expand_text(services.translate("<context_val:id>")), "neutral")
        end
    end
    services.messages.add(ctx:expand_text(services.translate("[foreach_test]monster group")), "neutral")
    do
        local _arr = {}; local _g = H.safe_id('monster_group', "GROUP_ANIMALPOUND_DOGS"); if _g then local r = services.spawns.group_members(_g); if r.ok and r.value then for _, e in ipairs(r.value) do table.insert(_arr, e.id and e.id.value or tostring(e)) end end end
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            services.messages.add(ctx:expand_text(services.translate("<context_val:id>")), "neutral")
        end
    end
    services.messages.add(ctx:expand_text(services.translate("[foreach_test]string array")), "neutral")
    do
        local _arr = { "a", "b", "c", "d", "e" }
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            services.messages.add(ctx:expand_text(services.translate("<context_val:id>")), "neutral")
        end
    end
    return true
    end

    COND["EOC_has_any_test"] = function(ctx)
        return (H.has_effect(H.u(ctx), "hot", "torso") or H.has_effect(H.u(ctx), "cold", "torso"))
    end

    EOC["EOC_has_any_test"] = function(ctx)
    if H.has_effect(H.u(ctx), "hot", "torso") or H.has_effect(H.u(ctx), "cold", "torso") then
        services.messages.add(ctx:expand_text(services.translate("You are hot or cold.")), "neutral")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are not hot or cold.")), "neutral")
        return false
    end
    end

    EOC["EOC_if_else_test"] = function(ctx)
    if "yes" == (H.var_str("actor", H.u(ctx), ctx, "eoc_sample_if_else_test", "")) then
        services.messages.add(ctx:expand_text(services.translate("You have variable.")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have variable.")), "neutral")
        if not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "eoc_sample_if_else_test", ""))) then
            H.set_var("actor", H.u(ctx), ctx, "eoc_sample_if_else_test", "yes")
            services.messages.add(ctx:expand_text(services.translate("Variable added.")), "neutral")
        end
    end
    return true
    end

    EOC["EOC_mon_reflection_attack"] = function(ctx)
    do
        local switch_val = ((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, (H.char_snap(H.npc(ctx)) or {}).creature.position; if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)())
        if switch_val == 0 then
            services.messages.add(ctx:expand_text(services.translate("Your reflection feasts directly on your essence.")), "neutral")
            H.set_char_val_extra(H.u(ctx), "sleepiness", math.min(((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.global_var_num("portal_dungeon_reflect_strength")), 1200), "=")
            H.set_var("global", nil, ctx, "portal_dungeon_reflect_strength", (H.global_var_num("portal_dungeon_reflect_strength")) + (3))
        elseif switch_val == 2 then
            services.messages.add(ctx:expand_text(services.translate("Your reflection uses your bond to feast on your essence.")), "neutral")
            H.set_char_val_extra(H.u(ctx), "sleepiness", math.min(((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.global_var_num("portal_dungeon_reflect_strength")), 1200), "=")
            H.set_var("global", nil, ctx, "portal_dungeon_reflect_strength", (H.global_var_num("portal_dungeon_reflect_strength")) + (1))
        elseif switch_val == 8 then
            do
                local switch_val_2 = services.random.native_int(0, H.round_half_away(10))
                if switch_val_2 == 0 then
                    services.messages.add(ctx:expand_text(services.translate("Your reflection clears the way between you two.")), "neutral")
                    H.eoc_loc_var(H.u(ctx), ctx, "global", "first", nil, nil, nil, nil, nil, false, true, {  }, {  })
                    H.eoc_loc_var(H.npc(ctx), ctx, "global", "second", nil, nil, nil, nil, nil, false, true, {  }, {  })
                    do local p1, p2, _g = H.get_tripoint_var("global", nil, ctx, "first"), H.get_tripoint_var("global", nil, ctx, "second"), H.safe_id('terrain_furniture_transform', "clear_portal_walls"); if p1 and p2 and _g then services.world.transform_line(p1, p2, _g) end end
                elseif switch_val_2 == 5 then
                    if (H.global_var_num("portal_dungeon_level") > 0) and (H.mons_nearby(H.u(ctx), { "mon_guilt" }, 1000, H.get_tripoint_var("global", nil, ctx, "dungeon_loc")) < 1) then
                        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_guilt") or H.safe_id('monster_group', "mon_guilt"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 2, max_radius = 4 }); 
                            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something deep inside you is manifested physically.")), 'warning') end
                        end end
                    end
                elseif switch_val_2 == 8 then
                    if (H.global_var_num("portal_dungeon_level") > 0) and (H.mons_nearby(H.u(ctx), { "mon_sloth" }, 1000, H.get_tripoint_var("global", nil, ctx, "dungeon_loc")) < 1) then
                        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_sloth") or H.safe_id('monster_group', "mon_sloth"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 2, max_radius = 4 }); 
                            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something deep inside you is manifested physically.")), 'warning') end
                        end end
                    end
                end
            end
        end
    end
    return true
    end

    COND["EOC_mon_swarm_structure_attack"] = function(ctx)
        return ((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, (H.char_snap(H.npc(ctx)) or {}).creature.position; if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) > 4
    end

    EOC["EOC_mon_swarm_structure_attack"] = function(ctx)
    if ((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, (H.char_snap(H.npc(ctx)) or {}).creature.position; if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) > 4 then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "swarm_target", nil, nil, nil, { min_radius = 1, max_radius = 2 }, nil, false, true, {  }, {  })
        if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.npc(ctx), "swarm_target", nil, H.npc(ctx)) end
        return true
    else
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_twisting_blade") or H.safe_id('monster_group', "mon_twisting_blade"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(3, 5)), hallucinations = math.floor(services.random.native_int(5, 10)), min_radius = 3, max_radius = 5, lifespan = { minimum = services.time.duration_from_turns(5), maximum = services.time.duration_from_turns(10) } }); 
        end end
        return false
    end
    end

    COND["EOC_mon_twisting_blade_attack"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false
    end

    EOC["EOC_mon_twisting_blade_attack"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false then
        H.eoc_add_effect(H.u(ctx), "nightmares", 64800, nil, nil, nil)
        local _a28 = H.u(ctx)
        if _a28 then services.characters.adjust(_a28, { pain = 3 }) end
        H.set_char_val_extra(H.u(ctx), "stamina", 20, "-=")
        return true
    end
    return false
    end

    COND["EOC_nether_glass_yrax_encounter"] = function(ctx)
        return (services.random.native_probability((1), (250)) and H.char_at_om_location(H.u(ctx), "nether_glass_deep")) == true
    end

    eoc_nether_glass_yrax_encounter = function(ctx)
    if services.random.native_probability((1), (250)) and H.char_at_om_location(H.u(ctx), "nether_glass_deep") then
        H.set_var("actor", H.u(ctx), ctx, "general_yrax_u_met_apeirohedra", "yes")
        H.run_eoc("capture_generic_nre_anomaly", ctx, nil, nil, nil)
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_yrax_apeirogon") or H.safe_id('monster_group', "mon_yrax_apeirogon"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 3, max_radius = 10, lifespan = { minimum = services.time.duration_from_turns(40), maximum = services.time.duration_from_turns(120) } }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("The emptiness yields before an all-encompassing construct.")), 'warning') end
        end end
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_yrax_trifacet") or H.safe_id('monster_group', "mon_yrax_trifacet"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 15, min_radius = 3, max_radius = 20, lifespan = { minimum = services.time.duration_from_turns(40), maximum = services.time.duration_from_turns(120) } }); 
        end end
        if services.gameplay.mods.is_loaded("mindovermatter") then
            H.run_eoc("EOC_MOM_FIFTH_SUN_ON_SEEING_YRAX_APEIROHEDRON", ctx, nil, nil, nil)
        end
        return true
    end
    return false
    end
    EOC["EOC_nether_glass_yrax_encounter"] = eoc_nether_glass_yrax_encounter

    EOC["EOC_player_see_test"] = function(ctx)
    do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_player_see_test_nest" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    return true
    end

    COND["EOC_player_see_test_nest"] = function(ctx)
        return H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true
    end

    EOC["EOC_player_see_test_nest"] = function(ctx)
    if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
        services.messages.add(ctx:expand_text(services.translate("You can see <u_name>.")), "neutral")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You can't see <u_name>.")), "neutral")
        return false
    end
    end

    EOC["EOC_query_tile_test_anywhere"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "pos") and 1 or 0)) then
        services.messages.add(ctx:expand_text(services.translate("<context_val:pos>")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    EOC["EOC_query_tile_test_around"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Choose direction")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "pos") and 1 or 0)) then
        services.messages.add(ctx:expand_text(services.translate("<context_val:pos>")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    EOC["EOC_query_tile_test_line_of_sight"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "pos") and 1 or 0)) then
        services.messages.add(ctx:expand_text(services.translate("<context_val:pos>")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    eoc_remove_amigara_effect = function(ctx)
    do local _eg = H.safe_id('effect', "effect_amigara"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_remove_amigara_effect"] = eoc_remove_amigara_effect

    EOC["EOC_repair_imperfect_doll"] = function(ctx)
    do local g = H.safe_id('item', "imperfect_doll_features"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "imperfect_doll_arms"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "imperfect_doll_legs"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    H.eoc_spawn_item(H.u(ctx), "imperfect_doll_complete", 1, false, false, nil)
    do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "imperfect_doll_to_couch"); if _p and _g then services.world.transform_radius(_p, 5, _g, nil) end end
    return true
    end

    COND["EOC_scenario_eldritch_ire"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ELDRITCH_IRE") == 1
    end

    EOC["EOC_scenario_eldritch_ire"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ELDRITCH_IRE") == 1 then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "zombie_horde_target_scen", nil, nil, nil, nil, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("context", nil, ctx, "zombie_horde_target_scen"); if _p then services.hordes.broadcast_signal(_p, math.floor((7000 + 1000))) end end
        services.messages.add(ctx:expand_text(services.translate("The air shudders with a foreboding presence.  They know where you are.")), "neutral")
        return true
    end
    return false
    end

    EOC["EOC_selector_test_1"] = function(ctx)
    H.set_var("global", nil, ctx, "key1", 1)
    return true
    end

    EOC["EOC_selector_test_2"] = function(ctx)
    H.set_var("global", nil, ctx, "key1", 2)
    return true
    end

    EOC["EOC_selector_test_3"] = function(ctx)
    H.set_var("global", nil, ctx, "key1", (ctx:get_number("val") or 0))
    return true
    end

    COND["EOC_selector_test_4"] = function(ctx)
        return 1 < 0
    end

    EOC["EOC_selector_test_4"] = function(ctx)
    if 1 < 0 then
        H.set_var("global", nil, ctx, "key1", (ctx:get_number("val") or 0))
        return true
    end
    return false
    end

    EOC["EOC_set_talker_test"] = function(ctx)
    do local _s = H.char_snap(H.u(ctx)); if _s and _s.id then H.set_var("global", nil, ctx, "u_character_id", _s.id) end end
    services.messages.add(ctx:expand_text(services.translate("Your character id is <global_val:u_character_id>")), "neutral")
    return true
    end

    COND["EOC_shifting_mass_attack"] = function(ctx)
        return not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)
    end

    EOC["EOC_shifting_mass_attack"] = function(ctx)
    if not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true) then
        H.set_char_val_extra(H.u(ctx), "sleepiness", math.min((((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.global_var_num("ps_str")) + 20), 1200), "=")
        H.set_char_val_extra(H.u(ctx), "stamina", (H.global_var_num("ps_str") + 50), "*=")
        H.set_var("actor", H.u(ctx), ctx, "sleep_deprivation", (H.var_num(H.u(ctx), "sleep_deprivation")) + (60))
        return true
    end
    return false
    end

    EOC["EOC_swap_glass_apple_for_arms"] = function(ctx)
    do local g = H.safe_id('item', "glass_apple"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    H.eoc_spawn_item(H.u(ctx), "imperfect_doll_arms", 1, false, false, nil)
    return true
    end

    EOC["EOC_swap_glass_boat_for_legs"] = function(ctx)
    do local g = H.safe_id('item', "glass_boat"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    H.eoc_spawn_item(H.u(ctx), "imperfect_doll_legs", 1, false, false, nil)
    return true
    end

    EOC["EOC_swap_glass_book_for_eyes"] = function(ctx)
    do local g = H.safe_id('item', "glass_book"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    H.eoc_spawn_item(H.u(ctx), "imperfect_doll_features", 1, false, false, nil)
    do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "glass_book_on_shelf"); if _p and _g then services.world.transform_radius(_p, 5, _g, nil) end end
    return true
    end

    EOC["EOC_teleport_test_do"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "teleport_test_pos")
    return true
    end

    eoc_teleport_test_other_do = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "global", nil, "teleport_test_pos", nil, H.npc(ctx)) end
    return true
    end
    EOC["EOC_teleport_test_other_do"] = eoc_teleport_test_other_do

    EOC["EOC_teleport_test_setloc"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "teleport_test_pos") and 1 or 0)) then
        services.messages.add(ctx:expand_text(services.translate("<context_val:pos>")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    COND["EOC_traveler_random_destination_direction"] = function(ctx)
        return not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", "")))
    end

    EOC["EOC_traveler_random_destination_direction"] = function(ctx)
    if not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", ""))) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "going_north"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "going_south"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "going_east"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "going_west"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end

    eoc_variable_weight_volume_test1 = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "weight_test", H.creature_weight(H.u(ctx)))
    H.set_var("actor", H.u(ctx), ctx, "volume_test", H.creature_volume(H.u(ctx)))
    services.messages.add(ctx:expand_text(services.translate("<u_name> weight: <u_val:weight_test> volume: <u_val:volume_test>")), "neutral")
    return true
    end
    EOC["EOC_variable_weight_volume_test1"] = eoc_variable_weight_volume_test1

    COND["EOC_veiled_butterfly_irradiate"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_veiled_butterfly_irradiate"] = function(ctx)
    if H.u(ctx) ~= nil then
        services.messages.add(ctx:expand_text(services.translate("The veiled butterfly's wings move in odd ways and a strange glow envelops you!")), "bad")
        H.set_char_val_extra(H.u(ctx), "rad", 20, "+=")
        return true
    end
    return false
    end

    EOC["EOC_vitrified_succession"] = function(ctx)
    services.time.reschedule("vitrified_farm_escape_key", services.time.duration_from_turns(0))
    return true
    end

    EOC["_EOC_HURT_WEAVER"] = function(ctx)
    do local _g, _a = H.safe_id('damage_type', "pure"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, 20, { body_part = H.safe_id('body_part', "torso") }) end end
    return true
    end

    eoc_hello_world_msg = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("hello world")), "neutral")
    return true
    end
    EOC["_EOC_hello_world_msg"] = eoc_hello_world_msg

    EOC["hear_false_sound"] = function(ctx)
    services.messages.add((services.snippets.native_random("schizo_hear_sound") or ''), "warning")
    return true
    end

    COND["is_disarmed"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "maimed_arm"))) and (not (H.has_effect(H.u(ctx), "disarmed")))
    end

    EOC["is_disarmed"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "maimed_arm"))) and (not (H.has_effect(H.u(ctx), "disarmed"))) then
        return true
    end
    return false
    end

    COND["lightning"] = function(ctx)
        return (((services.weather.current().weather and services.weather.current().weather.value) == "lightning") and services.random.native_probability(1, (600)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["lightning"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "lightning") and services.random.native_probability(1, (600)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("A flash of lightning illuminates your surroundings!")), "neutral")
        services.sound.play_if_audible("thunder_near", "environment", 80)
        services.weather.activate_lightning()
        services.weather.override_light(100, services.time.duration_from_turns(1), "")
        return true
    end
    return false
    end

    COND["scarlet_gust_1"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4")) and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["scarlet_gust_1"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4")) and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("Winds whisper in the distance.")), "neutral")
        return true
    end
    return false
    end

    COND["scarlet_gust_2"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4")) and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["scarlet_gust_2"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4")) and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("The wind moans through the fog.")), "neutral")
        do local _cur = H.weather_val('windpower'); local _nxt = 30; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_windpower(_val) end
        return true
    end
    return false
    end

    COND["scarlet_gust_3"] = function(ctx)
        return (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["scarlet_gust_3"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") and services.random.native_probability(1, (300)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("You hear winds howl high in the sky!")), "neutral")
        do local _cur = H.weather_val('windpower'); local _nxt = 50; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_windpower(_val) end
        return true
    end
    return false
    end

    COND["scarlet_lightning"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) and services.random.native_probability(1, (200)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["scarlet_lightning"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) and services.random.native_probability(1, (200)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("A flash of lightning illuminates the scarlet sky!")), "neutral")
        services.sound.play_if_audible("thunder_near", "environment", 80)
        services.weather.activate_lightning()
        services.weather.override_light(100, services.time.duration_from_turns(H.rand_int(1, 12)), "")
        return true
    end
    return false
    end

    COND["scarlet_thunder"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) and services.random.native_probability(1, (100)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["scarlet_thunder"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) and services.random.native_probability(1, (100)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("You hear a distant rumble of thunder.")), "neutral")
        services.sound.play_from_outdoors("thunder_far", "environment", 80)
        return true
    end
    return false
    end

    EOC["scenario_assassin_convict"] = function(ctx)
    return true
    end

    EOC["scenario_surrounded_zombie"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_ZOMBIE"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 5, min_radius = 12, max_radius = 30 }); 
    end end
    return true
    end

    EOC["scenario_surrounded_zombie_heavy"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_ZOMBIE"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 10, min_radius = 14, max_radius = 30 }); 
    end end
    return true
    end

    EOC["self_shout"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 20, "activity", (services.snippets.native_random("schizo_self_shout") or ''), false) end end
    return true
    end

    EOC["self_talk"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 5, "speech", (services.snippets.native_random("schizo_self_talk") or ''), false) end end
    return true
    end

    COND["snow"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "snowing") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["snow"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "snowing") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        if H.u(ctx) then services.characters.add_wet(H.u(ctx), 10) end
        return true
    end
    return false
    end

    COND["thunder"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "lightning")) and services.random.native_probability(1, (50)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["thunder"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "lightning")) and services.random.native_probability(1, (50)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("You hear a distant rumble of thunder.")), "neutral")
        services.sound.play_from_outdoors("thunder_far", "environment", 80)
        return true
    end
    return false
    end

    COND["vitrified_death"] = function(ctx)
        return H.has_effect(H.u(ctx), "VITRIFYING")
    end

    EOC["vitrified_death"] = function(ctx)
    if H.has_effect(H.u(ctx), "VITRIFYING") then
        services.messages.add((services.snippets.native_random("Vitrifaction_Final") or ''), "good")
        return true
    end
    return false
    end

    COND["EOC_BANISH_MONSTERS_AROUND_MANSION_CENTER"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(1)) == 0
    end

    EOC["EOC_BANISH_MONSTERS_AROUND_MANSION_CENTER"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(1)) == 0 then
        eoc_banish_self(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_BANISH_MONSTERS_AROUND_PLAYER"] = function(ctx)
    eoc_banish_self(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_HAUNTING_QUEUE_STOP"] = function(ctx)
    local _ach25 = H.safe_id("achievement", "achievement_officer_kill")
    if _ach25 then services.achievements.complete(_ach25) end
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HAUNTING_STOP", nil) end end
    return true
    end

    EOC["scenario_mansion_pursuit"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "mansion_centre", { terrain = "mansion_+4d" }, { z = -1 }, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    do local tp = H.get_tripoint_var("actor", H.u(ctx), ctx, "mansion_centre"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 11 * 1, (tp.y or 0) + 11 * 1, (tp.z or 0) + 0); H.set_var("actor", H.u(ctx), ctx, "mansion_centre", nt) end end
    eoc_banish_mansion_monsters(H.sub_ctx(ctx))
    eoc_spawn_mansion_monsters(H.sub_ctx(ctx))
    do local tp = H.get_tripoint_var("actor", H.u(ctx), ctx, "mansion_centre"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 0); H.set_var("actor", H.u(ctx), ctx, "mansion_centre", nt) end end
    eoc_banish_mansion_monsters(H.sub_ctx(ctx))
    eoc_spawn_mansion_monsters(H.sub_ctx(ctx))
    do local tp = H.get_tripoint_var("actor", H.u(ctx), ctx, "mansion_centre"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 1); H.set_var("actor", H.u(ctx), ctx, "mansion_centre", nt) end end
    eoc_banish_mansion_monsters(H.sub_ctx(ctx))
    eoc_spawn_mansion_monsters(H.sub_ctx(ctx))
    do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 12, nil); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "EOC_BANISH_MONSTERS_AROUND_PLAYER" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
    eoc_spawn_mansion_monsters_near_player(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_nether_glass_event"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "nether_glass") or H.char_at_om_location(H.u(ctx), "nether_glass_deep") or H.char_at_om_location(H.u(ctx), "microlab_portal_elevator_nether_glass")) == true
    end

    EOC["EOC_nether_glass_event"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "nether_glass") or H.char_at_om_location(H.u(ctx), "nether_glass_deep") or H.char_at_om_location(H.u(ctx), "microlab_portal_elevator_nether_glass") then
        H.run_eoc("EOC_nether_glass_no_map", ctx, nil, nil, nil)
        H.run_eoc("EOC_nether_glass_lost_tp", ctx, nil, nil, nil)
        eoc_nether_glass_yrax_encounter(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_last_amigara_death"] = function(ctx)
        return H.mons_nearby(H.npc(ctx), { "mon_amigara_horror" }, 1000, nil) < 1
    end

    EOC["EOC_last_amigara_death"] = function(ctx)
    if H.mons_nearby(H.npc(ctx), { "mon_amigara_horror" }, 1000, nil) < 1 then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "loc", nil, nil, nil, { max_radius = 2, passable_only = true }, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("context", nil, ctx, "loc"); local _g = H.safe_id('item_group', "amigara_drops"); if _p and _g then local _its = services.items.possible_from_group(_g); services.world.spawn_item(_p, _g, 1) end end
        eoc_remove_amigara_effect(H.sub_ctx(ctx))
        if ctx:has_speaker() then
            do local _eg = H.safe_id('effect', "effect_amigara"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            H.set_var("actor", H.u(ctx), ctx, "general_talk_clearead_amigara_mine", "yes")
            services.messages.add(ctx:expand_text(services.translate("As the last of the horrors fell dead, you notice a strange thing popped up from nowhere and dropped on the ground.")), "info")
        end
        return true
    end
    return false
    end

    EOC["EOC_selector_test"] = function(ctx)
    H.set_var("context", nil, ctx, "title", services.translate("EOC Selector Test"))
    H.set_var("context", nil, ctx, "name", "name_3")
    H.set_var("context", nil, ctx, "description", services.translate("option 3"))
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_selector_test_1"] == nil or E.cond["EOC_selector_test_1"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("name_1")), description = ctx:expand_text(services.translate("option 1")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_selector_test_1" end end
        do local _en = (E.cond["EOC_selector_test_2"] == nil or E.cond["EOC_selector_test_2"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("name_2")), description = ctx:expand_text(services.translate("option 2")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_selector_test_2" end end
        do local _en = (E.cond["EOC_selector_test_3"] == nil or E.cond["EOC_selector_test_3"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("<context_val:name>")), description = ctx:expand_text(services.translate("<context_val:description>")), enabled = _en, hotkey = "c" }); _targets[tostring(3)] = "EOC_selector_test_3" end end
        do local _en = (E.cond["EOC_selector_test_4"] == nil or E.cond["EOC_selector_test_4"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("should_fail")), description = ctx:expand_text(services.translate("should not be available")), enabled = _en, hotkey = "d" }); _targets[tostring(4)] = "EOC_selector_test_4" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("<context_val:title>")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    EOC["EOC_selector_test_hidden"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_selector_test_1"] == nil or E.cond["EOC_selector_test_1"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("name_1")), description = ctx:expand_text(services.translate("option 1")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_selector_test_1" end end
        do local _en = (E.cond["EOC_selector_test_2"] == nil or E.cond["EOC_selector_test_2"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("name_2")), description = ctx:expand_text(services.translate("option 2")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_selector_test_2" end end
        do local _en = (E.cond["EOC_selector_test_3"] == nil or E.cond["EOC_selector_test_3"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("name_3")), description = ctx:expand_text(services.translate("option 3")), enabled = _en, hotkey = "c" }); _targets[tostring(3)] = "EOC_selector_test_3" end end
        do local _en = (E.cond["EOC_selector_test_4"] == nil or E.cond["EOC_selector_test_4"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("should_fail")), description = ctx:expand_text(services.translate("should not be available")), enabled = _en, hotkey = "d" }); _targets[tostring(4)] = "EOC_selector_test_4" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    EOC["EOC_teleport_test_other"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "loc") and 1 or 0)) then
        eoc_teleport_test_other_do(H.sub_ctx(ctx))
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    EOC["EOC_variable_test"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("[Skill experience test]")), "neutral")
    H.set_var("actor", H.u(ctx), ctx, "skill_test", H.char_skill_exp(H.u(ctx), "swimming", false))
    services.messages.add(ctx:expand_text(services.translate("Swimming skill experience before: <u_val:skill_test>")), "neutral")
    local _a7 = H.u(ctx)
    local _sg8 = H.safe_id("skill", "swimming")
    if _a7 and _sg8 then services.skills.set(_a7, _sg8, { exercise_percent = math.floor((H.char_skill_exp(_a7, "swimming", false)) + (10)) }) end
    H.set_var("actor", H.u(ctx), ctx, "skill_test", H.char_skill_exp(H.u(ctx), "swimming", false))
    services.messages.add(ctx:expand_text(services.translate("Swimming skill experience after: <u_val:skill_test>")), "neutral")
    services.messages.add(ctx:expand_text(services.translate("[Weight and volume test]")), "neutral")
    eoc_variable_weight_volume_test1(H.sub_ctx(ctx))
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, nil, { "EOC_variable_weight_volume_test2" }, {  })
    return true
    end

    EOC["EOC_null_talker_test"] = function(ctx)
    eoc_hello_world_msg(H.sub_ctx(ctx, nil, "", ""))
    return true
    end

    EOC["EOC_teleport_test"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_teleport_test_setloc"] == nil or E.cond["EOC_teleport_test_setloc"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Set location")), description = ctx:expand_text(services.translate("Set location")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_teleport_test_setloc" end end
        do local _en = (E.cond["EOC_teleport_test_do"] == nil or E.cond["EOC_teleport_test_do"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Teleport")), description = ctx:expand_text(services.translate("Teleport")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_teleport_test_do" end end
        do local _en = (E.cond["EOC_teleport_test_other"] == nil or E.cond["EOC_teleport_test_other"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Teleport other")), description = ctx:expand_text(services.translate("Teleport other")), enabled = _en, hotkey = "c" }); _targets[tostring(3)] = "EOC_teleport_test_other" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

end
