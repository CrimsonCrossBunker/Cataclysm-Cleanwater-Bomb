-- Domain EOC handlers: Magiclysm / eoc_earthshaper_druid
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_earthshaper_map_item_01
    local eoc_earthshaper_map_item_02
    local eoc_earthshaper_map_item_03
    local eoc_earthshaper_map_item_04
    local eoc_earthshaper_map_item_05
    local eoc_earthshaper_map_item_06
    local eoc_earthshaper_sleep_in_earth_2
    local eoc_druid_caster_level_boost_1
    local eoc_druid_caster_level_boost_2
    local eoc_druid_caster_level_boost_3
    local eoc_druid_caster_level_boost_5
    local eoc_earthshaper_caster_level_boost_1
    local eoc_earthshaper_caster_level_boost_2
    local eoc_earthshaper_caster_level_boost_3
    local eoc_earthshaper_caster_level_boost_5

    EOC["EOC_ANIMIST_SLOW_FOOD_ROTTING_SPELL"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual_mult", nil, { { category = "food" }, { category = "drink" } }, { "EOC_ANIMIST_SLOW_FOOD_ROTTING_SPELL_ITEM" }, {  })
    return true
    end

    EOC["EOC_ANIMIST_SLOW_FOOD_ROTTING_SPELL_ITEM"] = function(ctx)
    do local _g = H.safe_id('json_flag', "IRRADIATED"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    do local _g = H.safe_id('json_flag', "NO_PARASITES"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    return true
    end

    EOC["EOC_ANIMIST_SPIRIT_WALKING"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_spirit_walking", ((30 + (H.char_spell_level(H.u(ctx), "animist_spirit_walking") * 3)) * H._jm_enhancement_proficiency_modifier(ctx)), nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "incorporeal", ((30 + (H.char_spell_level(H.u(ctx), "animist_spirit_walking") * 3)) * H._jm_enhancement_proficiency_modifier(ctx)), nil, nil, nil)
    do local _g = H.safe_id('mutation', "ANIMIST_BODY_OF_SPIRIT_APPEARANCE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    COND["EOC_ANIMIST_SPIRIT_WALKING_LOSE_APPEARANCE"] = function(ctx)
        return ("effect_spirit_walking" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_ANIMIST_SPIRIT_WALKING_LOSE_APPEARANCE"] = function(ctx)
    if "effect_spirit_walking" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.lose_trait(H.u(ctx), "ANIMIST_BODY_OF_SPIRIT_APPEARANCE")
        return true
    end
    return false
    end

    EOC["EOC_ARCHMAGE_BENEFITS_PROGRESSIVE_SCHOOL_DIFFICULTY_REDUCTIONS"] = function(ctx)
    H.set_spell_adj(H.u(ctx), "difficulty", "ANIMIST", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "ANIMIST") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "BIOMANCER", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "BIOMANCER") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "DRUID", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "DRUID") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "EARTHSHAPER", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "EARTHSHAPER") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "KELVINIST", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "KELVINIST") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "MAGUS", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "MAGUS") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "STORMSHAPER", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "STORMSHAPER") / 75))) * (-1)), (-6)), "=")
    H.set_spell_adj(H.u(ctx), "difficulty", "TECHNOMANCER", "", "", math.max((((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_spell_level_sum(H.u(ctx), "TECHNOMANCER") / 75))) * (-1)), (-6)), "=")
    return true
    end

    COND["EOC_BIOMANCER_BALEFUL_POLYMORPH_NPCS"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_BIOMANCER_BALEFUL_POLYMORPH_NPCS"] = function(ctx)
    if H.u(ctx) ~= nil then
        H.set_var("context", nil, ctx, "lower_damage_limit", (((H.char_spell_level(H.npc(ctx), "biomancer_baleful_polymorph") * 1.5) + 10) * H._jm_magiclysm_spell_failure_transformation_proficiency_adjustments_damage_npc(ctx)))
        H.set_var("context", nil, ctx, "upper_damage_limit", (((H.char_spell_level(H.npc(ctx), "biomancer_baleful_polymorph") * 3.6) + 25) * H._jm_magiclysm_spell_failure_transformation_proficiency_adjustments_damage_npc(ctx)))
        H.set_var("actor", H.u(ctx), ctx, "baleful_polymorph_damage", services.random.native_float((ctx:get_number("lower_damage_limit") or 0), (ctx:get_number("upper_damage_limit") or 0)))
        H.set_var("actor", H.u(ctx), ctx, "health_comparison", ((((((H.char_hp(H.u(ctx), "arm_l", false) + H.char_hp(H.u(ctx), "arm_r", false)) + H.char_hp(H.u(ctx), "leg_l", false)) + H.char_hp(H.u(ctx), "leg_r", false)) + H.char_hp(H.u(ctx), "torso", false)) + H.char_hp(H.u(ctx), "head", false)) / 3))
        if (H.var_num(H.u(ctx), "baleful_polymorph_damage") > H.var_num(H.u(ctx), "health_comparison")) and (not (H.char_has_trait(H.u(ctx), "BIOMANCER_NPC_WRETCH_POLYMORPH") == 1)) then
            services.messages.add(ctx:expand_text(services.translate("<u_name> transforms into a fleshwarped wretch.")), "neutral")
            do local _g = H.safe_id('mutation', "BIOMANCER_NPC_WRETCH_POLYMORPH"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        end
        return true
    end
    return false
    end

    COND["EOC_BIOMANCER_SLOW_BLEEDING"] = function(ctx)
        return not (H.char_has_flag(H.u(ctx), "BLOCK_SUPERNATURAL_HEALING"))
    end

    EOC["EOC_BIOMANCER_SLOW_BLEEDING"] = function(ctx)
    if not (H.char_has_flag(H.u(ctx), "BLOCK_SUPERNATURAL_HEALING")) then
        do
            local switch_val = H.char_spell_level(H.u(ctx), "biomancer_slow_bleeding")
            if switch_val == 0 then
                H.eoc_add_effect(H.u(ctx), "effect_biomancer_slow_bleeding_01", (((H.char_spell_level(H.u(ctx), "biomancer_slow_bleeding") * 360) + 900) * H._jm_enhancement_proficiency_modifier(ctx)), nil, nil, nil)
            elseif switch_val == 8 then
                H.eoc_add_effect(H.u(ctx), "effect_biomancer_slow_bleeding_02", (((H.char_spell_level(H.u(ctx), "biomancer_slow_bleeding") * 360) + 900) * H._jm_enhancement_proficiency_modifier(ctx)), nil, nil, nil)
            elseif switch_val == 15 then
                H.eoc_add_effect(H.u(ctx), "effect_biomancer_slow_bleeding_03", (((H.char_spell_level(H.u(ctx), "biomancer_slow_bleeding") * 360) + 900) * H._jm_enhancement_proficiency_modifier(ctx)), nil, nil, nil)
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your healing spell has no effect!")), "bad")
        return false
    end
    end

    COND["EOC_DRUID_SHIFTER_RAVEN_FORM_ASCEND"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_DRUID_SHIFTER_RAVEN_FORM_ASCEND"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "raven_form_fly_up_location", nil, nil, nil, { outdoor_only = true }, { dz = 1 }, false, true, {  }, {  })
        services.messages.add(ctx:expand_text(services.translate("Your wings carry you upward.")), "good")
        H.teleport_to_var(ctx, "context", nil, "raven_form_fly_up_location")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You cannot fly up with a ceiling above you!")), "bad")
        return false
    end
    end

    COND["EOC_DRUID_TRAVERSE_THE_WILDS_REMOVER"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_druid_traverse_the_wilds")) and ((not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) or ((not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "YOUNG"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "YOUNG") end)()))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 1) end)()))) == true
    end

    EOC["EOC_DRUID_TRAVERSE_THE_WILDS_REMOVER"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_druid_traverse_the_wilds")) and ((not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) or ((not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "YOUNG"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "YOUNG") end)()))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 1) end)())) then
        do local _eg = H.safe_id('effect', "effect_druid_traverse_the_wilds"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("As you approach civilization, your spell fades.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_DRUID_WATERWALKING_REMOVERE"] = function(ctx)
        return H.char_has_item(H.u(ctx), "aura_druid_waterwalk") and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "LIQUID"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "LIQUID") end)()))
    end

    EOC["EOC_DRUID_WATERWALKING_REMOVERE"] = function(ctx)
    if H.char_has_item(H.u(ctx), "aura_druid_waterwalk") and (not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "LIQUID"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "LIQUID") end)())) then
        do local g = H.safe_id('item', "aura_druid_waterwalk"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        services.messages.add(ctx:expand_text(services.translate("As you leave the water, your spell fades.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_DRUID_WATER_WALKING"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "LIQUID"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "LIQUID") end)()) == true
    end

    EOC["EOC_DRUID_WATER_WALKING"] = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "LIQUID"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "LIQUID") end)() then
        H.eoc_cast_spell(H.u(ctx), "druid_water_walking_real", false, { hit_self = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing on water to cast Water Strider's Walk")), "bad")
        return false
    end
    end

    COND["EOC_EARTHSHAPER_DANGERSENSE"] = function(ctx)
        return ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0
    end

    EOC["EOC_EARTHSHAPER_DANGERSENSE"] = function(ctx)
    if ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0 then
        H.eoc_add_effect(H.u(ctx), "effect_tremorsense", ((H.char_spell_level(H.u(ctx), "earthshaper_danger_sense") * 300) * H._jm_channeling_proficiency_modifier(ctx)), nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without a direct connection to the living earth, the spell fails.")), "bad")
        return false
    end
    end

    COND["EOC_EARTHSHAPER_DANGERSENSE_CHECKER"] = function(ctx)
        return (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1) and (H.has_effect(H.u(ctx), "effect_tremorsense"))
    end

    EOC["EOC_EARTHSHAPER_DANGERSENSE_CHECKER"] = function(ctx)
    if (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1) and (H.has_effect(H.u(ctx), "effect_tremorsense")) then
        do local _eg = H.safe_id('effect', "effect_tremorsense"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("As you break your connection to the living earth, your magical senses fade away.")), "bad")
        return true
    end
    return false
    end

    EOC["EOC_EARTHSHAPER_EARTH_GATE_TELEPORT_CHECK"] = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)() then
        services.messages.add(ctx:expand_text(services.translate("Select nearby earth to gate to.")), "neutral")
        if H.truthy((H.var_exists("context", nil, ctx, "earthshaper_earth_gate_location") and 1 or 0)) then
            if (function() local p = H.get_tripoint_var("context", nil, ctx, "earthshaper_earth_gate_location"); local fg = H.safe_id('json_flag', "DIGGABLE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "DIGGABLE") end)() then
                H.teleport_to_var(ctx, "context", nil, "earthshaper_earth_gate_location", { force = true })
                services.messages.add(ctx:expand_text(services.translate("You sink into the earth and re-emerge nearby.")), "neutral")
            else
                services.messages.add(ctx:expand_text(services.translate("You must select a patch of earth to transport to.")), "neutral")
            end
        else
            services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
        end
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on the living earth to use Earth Gate.")), "bad")
    end
    return true
    end

    COND["EOC_EARTHSHAPER_GRANITE_AEGIS"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtfloor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_clay" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmoundfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_tall" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_dead" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_white" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_region_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_shallow" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_puddle_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_concrete_y" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_concrete" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_y_olight" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_warning" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_y" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_r" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor_olight" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0)) == true
    end

    EOC["EOC_EARTHSHAPER_GRANITE_AEGIS"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtfloor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_clay" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmoundfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_tall" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_dead" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_white" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_region_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_shallow" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_puddle_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_concrete_y" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_concrete" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_y_olight" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_warning" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_y" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_r" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_thconc_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor_olight" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_strconc_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0) then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "earthshaper_granite_aegis_location", nil, nil, nil, { min_radius = 0, max_radius = 0, outdoor_only = false }, nil, false, true, {  }, {  })
        do local _p, _g = H.get_tripoint_var("global", nil, ctx, "earthshaper_granite_aegis_location"), H.safe_id('terrain_furniture_transform', "earthshaper_granite_aegis_to_stone"); if _p and _g then services.world.transform_radius(_p, 1, _g, nil) end end
        do local _p, _g = H.get_tripoint_var("global", nil, ctx, "earthshaper_granite_aegis_location"), H.safe_id('terrain_furniture_transform', "earthshaper_granite_aegis_to_stone_safe"); if _p and _g then services.world.transform_radius(_p, 0, _g, { delay = services.time.duration_from_turns(H.rand_int(0, 0)) }) end end
        do local _p, _g = H.get_tripoint_var("global", nil, ctx, "earthshaper_granite_aegis_location"), H.safe_id('terrain_furniture_transform', "earthshaper_granite_aegis_from_stone"); if _p and _g then services.world.transform_radius(_p, 1, _g, { delay = services.time.duration_from_turns(H.rand_int(5, 20)) }) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without a connection to the living earth or a flat surface of solid rock, the spell fails.")), "neutral")
        return false
    end
    end

    eoc_earthshaper_map_item_01 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_01" } }, { "EOC_EARTHSHAPER_MAP_ITEM_01_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_01"] = eoc_earthshaper_map_item_01

    EOC["EOC_EARTHSHAPER_MAP_ITEM_01_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_earthshaper_map_item_02 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_02" } }, { "EOC_EARTHSHAPER_MAP_ITEM_02_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_02"] = eoc_earthshaper_map_item_02

    EOC["EOC_EARTHSHAPER_MAP_ITEM_02_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_earthshaper_map_item_03 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_03" } }, { "EOC_EARTHSHAPER_MAP_ITEM_03_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_03"] = eoc_earthshaper_map_item_03

    EOC["EOC_EARTHSHAPER_MAP_ITEM_03_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_earthshaper_map_item_04 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_04" } }, { "EOC_EARTHSHAPER_MAP_ITEM_04_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_04"] = eoc_earthshaper_map_item_04

    EOC["EOC_EARTHSHAPER_MAP_ITEM_04_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_earthshaper_map_item_05 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_05" } }, { "EOC_EARTHSHAPER_MAP_ITEM_05_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_05"] = eoc_earthshaper_map_item_05

    EOC["EOC_EARTHSHAPER_MAP_ITEM_05_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_earthshaper_map_item_06 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_earthshaper_map_06" } }, { "EOC_EARTHSHAPER_MAP_ITEM_06_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_EARTHSHAPER_MAP_ITEM_06"] = eoc_earthshaper_map_item_06

    EOC["EOC_EARTHSHAPER_MAP_ITEM_06_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    EOC["EOC_EARTHSHAPER_REMOVE_CORPSES"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select diggable ground.")), "neutral")
    do local _o = H.get_tripoint_var("context", nil, ctx, "earthshaper_target_point"); if _o then local _pg = services.world.points_nearby(_o, { max_radius = math.floor(((H.char_spell_level(H.u(ctx), "earthshaper_remove_corpses") * 0.15) + 1)) }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "earthshaper_digging_point", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "earthshaper_target_point"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_rock_floor_no_roof" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "earthshaper_target_point"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_rock_floor" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "earthshaper_target_point"); local fg = H.safe_id('json_flag', "DIGGABLE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "DIGGABLE") end)()) then for _, _eid in ipairs({ "EOC_EARTHSHAPER_REMOVE_CORPSES_PER_TILE" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
    return true
    end

    EOC["EOC_EARTHSHAPER_REMOVE_CORPSES_HIT_CORPSES"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    EOC["EOC_EARTHSHAPER_REMOVE_CORPSES_PER_TILE"] = function(ctx)
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", H.get_tripoint_var("context", nil, ctx, "earthshaper_digging_point"), 0, 0, nil, { {  } }, { "EOC_EARTHSHAPER_REMOVE_CORPSES_HIT_CORPSES" })
    return true
    end

    EOC["EOC_EARTHSHAPER_REPAIR_METAL_STONE"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", nil, { { wielded_only = true }, {  }, {  }, {  }, {  }, {  }, {  }, {  }, {  } }, { "EOC_EARTHSHAPER_REPAIR_METAL_STONE_ITEM" }, {  })
    return true
    end

    COND["EOC_EARTHSHAPER_REPAIR_METAL_STONE_ITEM"] = function(ctx)
        return not (H.char_has_flag(H.npc(ctx), "NO_REPAIR"))
    end

    EOC["EOC_EARTHSHAPER_REPAIR_METAL_STONE_ITEM"] = function(ctx)
    if not (H.char_has_flag(H.npc(ctx), "NO_REPAIR")) then
        H.set_char_hp(H.npc(ctx), "ALL", ((H.char_hp(H.npc(ctx), "bp_null", true) * ((H.char_spell_level(H.u(ctx), "earthshaper_repair_metal_stone") * 0.03) + 0.1)) * H._jm_channeling_proficiency_modifier(ctx)), "+=")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The magic simply does not take hold.  The item cannot be repaired, even with sorcery.")), "bad")
        return false
    end
    end

    COND["EOC_EARTHSHAPER_SLEEP_IN_EARTH_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_smooth" end)()) or (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())))) == true
    end

    eoc_earthshaper_sleep_in_earth_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_smooth" end)()) or (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "earthshaper_sleep_in_earth", nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = -9 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "earthshaper_sleep_in_earth_return", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        if (function() local p = H.get_tripoint_var("actor", H.u(ctx), ctx, "earthshaper_sleep_in_earth"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_rock" end)() then
            services.messages.add(ctx:expand_text(services.translate("As you complete the spell, the earth parts beneath you and you sink down into the stone.")), "good")
            H.teleport_to_var(ctx, "actor", H.u(ctx), "earthshaper_sleep_in_earth", { force = true })
            do local _g = H.safe_id('mutation', "EARTHSHAPER_STONE_SLEEP"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        else
            services.messages.add(ctx:expand_text(services.translate("As you nearly complete the spell, you stop in your tracks.  There's something odd about the ground below you, and sinking into it would be too dangerous.")), "mixed")
            local _a10 = H.u(ctx)
            if _a10 then services.spells.set_mana_raw(_a10, math.floor((H.char_mana(_a10, "current")) + (800 * (1 / H._jm_enhancement_proficiency_modifier(ctx))))) end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing on the living earth to sink into the stone!")), "bad")
        return false
    end
    end
    EOC["EOC_EARTHSHAPER_SLEEP_IN_EARTH_2"] = eoc_earthshaper_sleep_in_earth_2

    COND["EOC_EARTHSHAPER_SLEEP_IN_EARTH_REMOVER"] = function(ctx)
        return (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))) and (H.char_has_trait(H.u(ctx), "EARTHSHAPER_STONE_SLEEP") == 1)
    end

    EOC["EOC_EARTHSHAPER_SLEEP_IN_EARTH_REMOVER"] = function(ctx)
    if (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))) and (H.char_has_trait(H.u(ctx), "EARTHSHAPER_STONE_SLEEP") == 1) then
        H.lose_trait(H.u(ctx), "EARTHSHAPER_STONE_SLEEP")
        return true
    end
    return false
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING_AXE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "eshaper_spawn_axe", false, nil)
    return true
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING_HAMMER"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "eshaper_spawn_hammer", false, nil)
    return true
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING_KNIFE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "eshaper_spawn_knife", false, nil)
    return true
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING_PICKAXE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "eshaper_spawn_pickaxe", false, nil)
    return true
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING_SHOVEL"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "eshaper_spawn_shovel", false, nil)
    return true
    end

    COND["EOC_animist_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ANIMIST") == 1
    end

    EOC["EOC_animist_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ANIMIST") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", H.field_strength(H.u(ctx), "fd_blood", nil))
        H.set_spell_adj(H.u(ctx), "level", "ANIMIST", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "ANIMIST")), "=")
        return true
    end
    return false
    end

    COND["EOC_biomancer_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "BIOMANCER") == 1
    end

    EOC["EOC_biomancer_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "BIOMANCER") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", math.max(0, H.creature_effect_intensity(H.u(ctx), "biomancer_cl_booster_effect")))
        H.set_spell_adj(H.u(ctx), "level", "BIOMANCER", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "BIOMANCER")), "=")
        return true
    end
    return false
    end

    COND["EOC_druid_caster_level_boost_1"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_white" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)())) == true
    end

    eoc_druid_caster_level_boost_1 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_white" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_moss_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_forestfloor" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 1)
        return true
    end
    return false
    end
    EOC["EOC_druid_caster_level_boost_1"] = eoc_druid_caster_level_boost_1

    COND["EOC_druid_caster_level_boost_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_tall" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_long" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_harvested" end)())) == true
    end

    eoc_druid_caster_level_boost_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_tall" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_long" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_harvested" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 2)
        return true
    end
    return false
    end
    EOC["EOC_druid_caster_level_boost_2"] = eoc_druid_caster_level_boost_2

    COND["EOC_druid_caster_level_boost_3"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_long" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_tall" end)())) == true
    end

    eoc_druid_caster_level_boost_3 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_long" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_bamboo_tall" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 3)
        return true
    end
    return false
    end
    EOC["EOC_druid_caster_level_boost_3"] = eoc_druid_caster_level_boost_3

    COND["EOC_druid_caster_level_boost_5"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_tree_young" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mega_fern" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus_colony" end)())) == true
    end

    eoc_druid_caster_level_boost_5 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_tree_young" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mega_fern" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus_colony" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 5)
        return true
    end
    return false
    end
    EOC["EOC_druid_caster_level_boost_5"] = eoc_druid_caster_level_boost_5

    COND["EOC_earthshaper_caster_level_boost_1"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandbox" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtfloor_no_roof" end)())) == true
    end

    eoc_earthshaper_caster_level_boost_1 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandbox" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mud" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtfloor_no_roof" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 1)
        return true
    end
    return false
    end
    EOC["EOC_earthshaper_caster_level_boost_1"] = eoc_earthshaper_caster_level_boost_1

    COND["EOC_earthshaper_caster_level_boost_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_clay" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmoundfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmound" end)())) == true
    end

    eoc_earthshaper_caster_level_boost_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_clay" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_claymound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sandmound" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmoundfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirtmound" end)()) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 2)
        return true
    end
    return false
    end
    EOC["EOC_earthshaper_caster_level_boost_2"] = eoc_earthshaper_caster_level_boost_2

    COND["EOC_earthshaper_caster_level_boost_3"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_shallow" end)()) == true
    end

    eoc_earthshaper_caster_level_boost_3 = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_shallow" end)() then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 3)
        return true
    end
    return false
    end
    EOC["EOC_earthshaper_caster_level_boost_3"] = eoc_earthshaper_caster_level_boost_3

    COND["EOC_earthshaper_caster_level_boost_5"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit" end)()) == true
    end

    eoc_earthshaper_caster_level_boost_5 = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit" end)() then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 5)
        return true
    end
    return false
    end
    EOC["EOC_earthshaper_caster_level_boost_5"] = eoc_earthshaper_caster_level_boost_5

    COND["EOC_perk_caster_level_up_animist"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_animist") == 1
    end

    EOC["EOC_perk_caster_level_up_animist"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_animist") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "ANIMIST", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_biomancer"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_biomancer") == 1
    end

    EOC["EOC_perk_caster_level_up_biomancer"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_biomancer") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "BIOMANCER", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_druid"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_druid") == 1
    end

    EOC["EOC_perk_caster_level_up_druid"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_druid") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "DRUID", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_earthshaper"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_earthshaper") == 1
    end

    EOC["EOC_perk_caster_level_up_earthshaper"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_earthshaper") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "EARTHSHAPER", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_EARTHSHAPER_MAP"] = function(ctx)
        return ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0
    end

    EOC["EOC_EARTHSHAPER_MAP"] = function(ctx)
    if ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= 0 then
        do
            local switch_val = H.char_spell_level(H.u(ctx), "earthshaper_reveal_world_map")
            if switch_val == 0 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_01", 1, false, false, nil)
                eoc_earthshaper_map_item_01(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_01"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 3 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_02", 1, false, false, nil)
                eoc_earthshaper_map_item_02(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_02"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 6 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_03", 1, false, false, nil)
                eoc_earthshaper_map_item_03(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_03"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 9 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_04", 1, false, false, nil)
                eoc_earthshaper_map_item_04(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_04"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 12 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_05", 1, false, false, nil)
                eoc_earthshaper_map_item_05(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_05"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 15 then
                H.eoc_spawn_item(H.u(ctx), "item_earthshaper_map_06", 1, false, false, nil)
                eoc_earthshaper_map_item_06(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_earthshaper_map_06"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without a direct connection to the living earth, the spell fails.")), "neutral")
        return false
    end
    end

    COND["EOC_EARTHSHAPER_SLEEP_IN_EARTH"] = function(ctx)
        return not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))
    end

    EOC["EOC_EARTHSHAPER_SLEEP_IN_EARTH"] = function(ctx)
    if not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9)) then
        eoc_earthshaper_sleep_in_earth_2(H.sub_ctx(ctx))
        return true
    else
        H.teleport_to_var(ctx, "actor", H.u(ctx), "earthshaper_sleep_in_earth_return")
        services.messages.add(ctx:expand_text(services.translate("As you recite the words of release, you feel yourself rising until you stand in the clear air once again.")), "good")
        return false
    end
    end

    EOC["EOC_EARTHSHAPER_UTILITY_MOLDING"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_HAMMER"] == nil or E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_HAMMER"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Summon Hammer")), description = ctx:expand_text(services.translate("Transform the living earth into a hammer.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_EARTHSHAPER_UTILITY_MOLDING_HAMMER" end end
        do local _en = (E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_PICKAXE"] == nil or E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_PICKAXE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Summon Pickaxe")), description = ctx:expand_text(services.translate("Transform the living earth into a pickaxe.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_EARTHSHAPER_UTILITY_MOLDING_PICKAXE" end end
        do local _en = (E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_AXE"] == nil or E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_AXE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Summon Axe")), description = ctx:expand_text(services.translate("Transform the living earth into an axe.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_EARTHSHAPER_UTILITY_MOLDING_AXE" end end
        do local _en = (E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_KNIFE"] == nil or E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_KNIFE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Summon Knife")), description = ctx:expand_text(services.translate("Transform the living earth into a knife.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_EARTHSHAPER_UTILITY_MOLDING_KNIFE" end end
        do local _en = (E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_SHOVEL"] == nil or E.cond["EOC_EARTHSHAPER_UTILITY_MOLDING_SHOVEL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Summon Shovel")), description = ctx:expand_text(services.translate("Transform the living earth into a shovel.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_EARTHSHAPER_UTILITY_MOLDING_SHOVEL" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_druid_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DRUID") == 1
    end

    EOC["EOC_druid_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DRUID") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", 0)
        eoc_druid_caster_level_boost_1(H.sub_ctx(ctx))
        eoc_druid_caster_level_boost_2(H.sub_ctx(ctx))
        eoc_druid_caster_level_boost_3(H.sub_ctx(ctx))
        eoc_druid_caster_level_boost_5(H.sub_ctx(ctx))
        H.set_spell_adj(H.u(ctx), "level", "DRUID", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "DRUID")), "=")
        return true
    end
    return false
    end

    COND["EOC_earthshaper_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "EARTHSHAPER") == 1
    end

    EOC["EOC_earthshaper_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "EARTHSHAPER") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", math.max(0, (-((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()))))
        eoc_earthshaper_caster_level_boost_1(H.sub_ctx(ctx))
        eoc_earthshaper_caster_level_boost_2(H.sub_ctx(ctx))
        eoc_earthshaper_caster_level_boost_3(H.sub_ctx(ctx))
        eoc_earthshaper_caster_level_boost_5(H.sub_ctx(ctx))
        H.set_spell_adj(H.u(ctx), "level", "EARTHSHAPER", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "EARTHSHAPER")), "=")
        return true
    end
    return false
    end

end
