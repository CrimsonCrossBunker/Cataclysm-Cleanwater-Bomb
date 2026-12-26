-- Item hooks, runtime use/tick handlers, and item content bindings migrated from eoc_items.lua.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local ITEM_OR_CREATURE_PARAMS = {
    actor = "creature?",
    target = "creature?",
    target_item = "item?",
    item = "item?",
}

local ITEM_ONLY_PARAMS = {
    actor = "creature?",
    target_item = "item?",
    item = "item?",
}

local MIGO_FUNCTIONS = { "morale", "focus", "pain", "sleepiness" }

hooks.define {
    id = "dda:items.damage_item_simple",
    kind = "action",
    params = ITEM_OR_CREATURE_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local tgt = H.resolve_item(p) or H.resolve_target(p)
        local hp_before = H.entity_hp(tgt, "ALL", false)
        H.set_entity_hp(tgt, "ALL", 1000, "-=")
        local hp_after = H.entity_hp(tgt, "ALL", false)
        H.msg(
            "<npc_name> have had <context_val:hp_before> hp, now has <context_val:hp_after> hp.",
            "neutral",
            actor,
            tgt,
            { hp_before = hp_before, hp_after = hp_after }
        )
        return true
    end,
}

hooks.define {
    id = "dda:items.find_item_simple",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.run_inv_items(actor, {
            slot = "wielded",
            mode = "all",
            on_item = function(item)
                hooks.call("dda:items.damage_item_simple", { actor = actor, target_item = item })
            end,
        })
        return true
    end,
}

hooks.define {
    id = "dda:items.damage_item",
    kind = "action",
    params = ITEM_OR_CREATURE_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local tgt = H.resolve_item(p) or H.resolve_target(p)
        local input = services.interaction.input_number(
            services.translate("Amount of damage, 1000 is one bar of damage."),
            1000
        )
        if input and input.accepted ~= false and input.value ~= nil then
            H.set_entity_hp(tgt, "ALL", input.value, "-=")
            H.msg("Dealt damage to all items.", "neutral", actor, tgt)
        end
        return true
    end,
}

hooks.define {
    id = "dda:items.find_item",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.run_inv_items(actor, {
            mode = "manual_mult",
            on_item = function(item)
                hooks.call("dda:items.damage_item", { actor = actor, target_item = item })
            end,
        })
        return true
    end,
}

hooks.define {
    id = "dda:items.cause_explosion",
    kind = "action",
    params = {
        actor = "creature?",
        pos = "tripoint?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local pos = p and p.pos or nil
        if not pos and services.targeting and services.targeting.choose_map_square then
            pos = services.targeting.choose_map_square(services.translate("Select point."), nil, false)
        elseif not pos then
            H.msg("Select point.", "neutral", actor)
        end
        if pos and actor then
            local power_in = services.interaction.input_number(services.translate("explosion power"), 25000)
            if power_in and power_in.accepted ~= false and power_in.value ~= nil then
                services.characters.explosion(actor, { power = power_in.value, target = pos })
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:items.apply_fault",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
        str = "string?",
        is_group = "boolean?",
        is_force = "boolean?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p) or H.resolve_target(p)
        local fault_str = p and p.str or ""
        if fault_str == "" then
            local ir = services.interaction.input_text(H.expand_text("", actor), { default = "" })
            if ir and ir.accepted then
                fault_str = ir.value or ""
            end
        end
        local is_group = p and p.is_group
        if is_group == nil then
            is_group = services.interaction.confirm(
                H.expand_text("Provided id is fault_type or fault?  \"Yes\" for fault_type, \"No\" for fault_id", actor)
            ) == true
        end
        local is_force = p and p.is_force
        if is_force == nil then
            is_force = services.interaction.confirm(H.expand_text("Forced?", actor)) == true
        end
        local opts = is_force and { force = true } or nil
        if is_group then
            local target = item_handle
            if not (target and target.kind == "item") and actor and H.item_snap(actor, 0) then
                target = actor
            end
            if target then
                services.items.set_random_fault(target, fault_str, opts)
            end
            H.msg(
                "<npc_name> has random fault from fault_type \"<context_val:str>\" added, if such group exists.",
                "neutral",
                actor,
                item_handle,
                { str = fault_str }
            )
        else
            local gid = H.safe_id("fault", fault_str)
            if item_handle and gid then
                services.items.set_fault(item_handle, gid, opts)
            end
            H.msg(
                "<npc_name> has \"<context_val:str>\" fault added, if such id exists.",
                "neutral",
                actor,
                item_handle,
                { str = fault_str }
            )
        end
        return true
    end,
}

hooks.define {
    id = "dda:items.find_item_fault",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.run_inv_items(actor, {
            mode = "manual_mult",
            on_item = function(item)
                hooks.call("dda:items.apply_fault", { actor = actor, target_item = item })
            end,
        })
        return true
    end,
}

hooks.define {
    id = "dda:items.migo_bio_tech_interest_slight",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.prob(1, 3) then
            H.msg("You have a slight feeling of being watched.", "neutral", actor)
            H.set_var(actor, "migo_interest_interest_migo_interest", H.var_num(actor, "migo_interest_interest_migo_interest") + 1)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:items.migo_bio_tech_interest_intense",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.prob(1, 100) then
            H.msg("You have an intense feeling of being watched.", "neutral", actor)
            H.set_var(actor, "migo_interest_interest_migo_interest", H.var_num(actor, "migo_interest_interest_migo_interest") + 10)
            return true
        end
        return false
    end,
}

local function can_migo_bio_tech_setup(p)
    local item_handle = H.resolve_item(p)
    return item_handle ~= nil and H.var_str(item_handle, "mbt_f_function_set", "") ~= "yes"
end

hooks.define {
    id = "dda:items.migo_bio_tech_setup",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    when = can_migo_bio_tech_setup,
    run = function(p)
        if not can_migo_bio_tech_setup(p) then
            return false
        end
        local item_handle = H.resolve_item(p)
        H.set_var(item_handle, "mbt_f_function_set", "yes")
        H.set_var(item_handle, "mbt_f_function", MIGO_FUNCTIONS[H.rand_int(1, #MIGO_FUNCTIONS)])
        return true
    end,
}

local function has_migo_mode(p, mode)
    local item_handle = H.resolve_item(p)
    return item_handle ~= nil and H.var_str(item_handle, "mbt_f_function", "") == mode
end

hooks.define {
    id = "dda:items.migo_bio_tech_morale",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    when = function(p) return has_migo_mode(p, "morale") end,
    run = function(p)
        if not has_migo_mode(p, "morale") then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg("You feel amazing!", "neutral", actor)
        H.add_morale(actor, "morale_migo_bio_tech", 30, 50, 43200, 36000)
        return true
    end,
}

hooks.define {
    id = "dda:items.migo_bio_tech_focus",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    when = function(p) return has_migo_mode(p, "focus") end,
    run = function(p)
        if not has_migo_mode(p, "focus") then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg("You feel incredibly focused!", "neutral", actor)
        H.set_char_val_extra(actor, "focus", math.min(H.char_val_extra(actor, "focus") + 30, 130), "+=")
        return true
    end,
}

hooks.define {
    id = "dda:items.migo_bio_tech_pain",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    when = function(p) return has_migo_mode(p, "pain") end,
    run = function(p)
        if not has_migo_mode(p, "pain") then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg("You feel your aches and pains fade away!", "neutral", actor)
        if actor then
            services.needs.modify_base_pain(actor, -30)
        end
        return true
    end,
}

hooks.define {
    id = "dda:items.migo_bio_tech_sleepiness",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    when = function(p) return has_migo_mode(p, "sleepiness") end,
    run = function(p)
        if not has_migo_mode(p, "sleepiness") then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg("You instantly feel more awake!", "neutral", actor)
        H.set_char_val_extra(actor, "sleepiness", 30, "-=")
        return true
    end,
}

hooks.define {
    id = "dda:items.activate_rm13_sans_rebreather",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p)
        H.transform_item(item_handle, "rm13_armor_on", { active = true })
        H.msg(
            "You activate your RM13 combat armor.\nCyclonic air scrubber:          ONLINE.\nRebreather system:             <color_light_red>OFFLINE</color>.\nAcoustic dampening system:      ONLINE.\nDimensional dampening system:   ONLINE.\nThermal regulation system:      ONLINE.\nVision enhancement system:      ONLINE.\nElectro-reactive armor system:  ONLINE.\nAll systems normal.",
            "neutral",
            actor,
            item_handle
        )
        return true
    end,
}

hooks.define {
    id = "dda:items.string_dimension_phase_immersion_suit_false_start",
    kind = "action",
    params = ITEM_ONLY_PARAMS,
    run = function(p)
        H.msg("The device emits a whispered word: \"ḫuliam\"", "neutral", H.resolve_actor(p), H.resolve_item(p))
        return true
    end,
}

local MASK_TRANSFORMS = {
    { id = "dda:items.military_papr_mask_to_scba", target_id = "military_papr_mask_asr", msg = "You switch airflow to the SCBA regulator." },
    { id = "dda:items.military_scba_mask_to_papr", target_id = "military_papr_mask", msg = "You switch airflow to PAPR mode." },
    { id = "dda:items.military_filter_mask_to_papr", target_id = "military_papr_mask", msg = "You switch airflow to PAPR mode." },
}

for i = 1, #MASK_TRANSFORMS do
    local spec = MASK_TRANSFORMS[i]
    hooks.define {
        id = spec.id,
        kind = "action",
        params = ITEM_ONLY_PARAMS,
        run = function(p)
            local actor = H.resolve_actor(p)
            local item_handle = H.resolve_item(p)
            H.transform_item(item_handle, spec.target_id)
            H.msg(spec.msg, "neutral", actor, item_handle)
            return true
        end,
    }
end

local SIMPLE_ITEM_HANDLERS = {
    { handler = "item_use_activate_rm13_sans_rebreather", hook = "dda:items.activate_rm13_sans_rebreather", with_item = true, ret = 0 },
    { handler = "item_use_activate_robofac_lens_helmet", hook = "dda:robofac.activate_robofac_lens_helmet", with_item = true, ret = 0 },
    { handler = "item_use_activate_robofac_lens_helmet_pat", hook = "dda:robofac.activate_robofac_lens_helmet_pat", with_item = true, ret = 0 },
    { handler = "item_use_robofac_pat_chatting_on_radio", hook = "dda:exodii_robofac.robofac_pat_chatting_on_radio", with_item = true, ret = 0 },
    { handler = "item_tick_pat_ar_activate", hook = "dda:exodii_robofac.pat_ar_activate", with_item = true, ret = 0 },
    { handler = "item_use_activate_robofac_arm", hook = "dda:robofac.activate_robofac_arm", with_item = true, ret = 0 },
    { handler = "item_use_activate_robofac_back", hook = "dda:robofac.activate_robofac_back", with_item = true, ret = 0 },
    { handler = "item_use_activate_robofac_leg", hook = "dda:robofac.activate_robofac_leg", with_item = true, ret = 0 },
    { handler = "item_tick_pat_advanced_ar_activate", hook = "dda:exodii_robofac.pat_advanced_ar_activate", with_item = true, ret = 0 },
    { handler = "item_use_portal_storm_cell", hook = "dda:portal_storm.cell", with_item = false, ret = 1 },
    { handler = "item_use_portal_teleport_unstable_rift", hook = "dda:portal_storm.portal_teleport_unstable_rift", with_item = false, ret = 1 },
    { handler = "item_use_find_item_simple", hook = "dda:items.find_item_simple", with_item = false, ret = 0 },
    { handler = "item_use_find_item", hook = "dda:items.find_item", with_item = false, ret = 0 },
    { handler = "item_use_cause_explosion", hook = "dda:items.cause_explosion", with_item = false, ret = 0 },
    { handler = "item_use_find_item_fault", hook = "dda:items.find_item_fault", with_item = false, ret = 0 },
    { handler = "item_use_dimension_swap_test", hook = "dda:refugee_factions.dimension_swap_test", with_item = false, ret = 0 },
    { handler = "item_tick_exodii_wrist_computer_record_labyrinth_location", hook = "dda:exodii_robofac.exodii_wrist_computer_record_labyrinth_location", with_item = true, ret = 0 },
    { handler = "item_use_use_hair_dye_kit", hook = "dda:bionics_mutations.use_hair_dye_kit", with_item = false, ret = 0 },
    { handler = "item_use_string_dimension_phase_immersion_suit_false_start", hook = "dda:items.string_dimension_phase_immersion_suit_false_start", with_item = true, ret = 0 },
    { handler = "item_use_military_papr_mask_to_scba", hook = "dda:items.military_papr_mask_to_scba", with_item = true, ret = 0 },
    { handler = "item_use_military_scba_mask_to_papr", hook = "dda:items.military_scba_mask_to_papr", with_item = true, ret = 0 },
    { handler = "item_use_military_filter_mask_to_papr", hook = "dda:items.military_filter_mask_to_papr", with_item = true, ret = 0 },
}

for i = 1, #SIMPLE_ITEM_HANDLERS do
    local entry = SIMPLE_ITEM_HANDLERS[i]
    ccb.runtime.handler(entry.handler, function(payload)
        local args = { actor = payload and payload.character or nil }
        if entry.with_item then
            args.target_item = payload and payload.item or nil
        end
        local executed = hooks.call(entry.hook, args)
        if entry.ret > 0 and executed ~= true then
            return 0
        end
        return entry.ret
    end)
end

ccb.runtime.handler("item_use_balthazar_radio_false_balthazar_radio_true", function(payload)
    local args = {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    }
    hooks.call("dda:robofac.balthazar_radio_false", args)
    hooks.call("dda:robofac.balthazar_radio_true", args)
    return 0
end)

ccb.runtime.handler("item_use_migo_bio_tech_interest_slight_migo_bio_tech_interest_intense", function(payload)
    local args = {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    }
    hooks.call("dda:items.migo_bio_tech_interest_slight", args)
    hooks.call("dda:items.migo_bio_tech_interest_intense", args)
    hooks.call("dda:items.migo_bio_tech_setup", args)
    hooks.call("dda:items.migo_bio_tech_morale", args)
    hooks.call("dda:items.migo_bio_tech_focus", args)
    hooks.call("dda:items.migo_bio_tech_pain", args)
    hooks.call("dda:items.migo_bio_tech_sleepiness", args)
    return 0
end)

local ITEM_BINDINGS = {
    { id = "rm13_armor", uses = { { "item_use_activate_rm13_sans_rebreather", ccb.content.text("Activate armor + cyclonic air scrubber") } } },
    { id = "robofac_lens_helmet", uses = { { "item_use_activate_robofac_lens_helmet", ccb.content.text("Turn on") } } },
    { id = "robofac_lens_helmet_pat", uses = { { "item_use_activate_robofac_lens_helmet_pat", ccb.content.text("Turn on") } } },
    { id = "robofac_lens_helmet_pat_on", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Hail Pat on the radio") } }, tick = "item_tick_pat_ar_activate" },
    { id = "integrated_bio_robofac_xmarm", uses = { { "item_use_activate_robofac_arm", ccb.content.text("Turn on") } } },
    { id = "integrated_bio_robofac_xmback", uses = { { "item_use_activate_robofac_back", ccb.content.text("Turn on") } } },
    { id = "integrated_bio_robofac_xmleg", uses = { { "item_use_activate_robofac_leg", ccb.content.text("Turn on") } } },
    { id = "integrated_pat_radio", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Activate"), ccb.content.text("Hail Pat on the radio") } } },
    { id = "integrated_pat_transponder", tick = "item_tick_pat_advanced_ar_activate" },
    { id = "escape_stone", uses = { { "item_use_portal_storm_cell", ccb.content.text("Activate"), ccb.content.text("Seems like a targeted spatial distortion.") } } },
    { id = "unstable_rift", uses = { { "item_use_portal_teleport_unstable_rift", ccb.content.text("Activate"), ccb.content.text("Seems like a random spatial distortion.") } } },
    { id = "debug_item_damager", uses = { { "item_use_find_item_simple", "Damage item" } } },
    { id = "debug_item_damager_adv", uses = { { "item_use_find_item", "Damage item" } } },
    { id = "debug_mortar", uses = { { "item_use_cause_explosion", "Cause explosion" } } },
    { id = "debug_apply_fault", uses = { { "item_use_find_item_fault", "Damage item" } } },
    { id = "debug_dimension_traveller", uses = { { "item_use_dimension_swap_test", ccb.content.text_without_extraction("Change dimension") } } },
    { id = "exodii_wrist_computer_on", tick = "item_tick_exodii_wrist_computer_record_labyrinth_location" },
    { id = "pat_earpiece", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Hail Pat on the radio") } }, tick = "item_tick_pat_advanced_ar_activate" },
    { id = "pat_earpiece_on", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Hail Pat on the radio") } }, tick = "item_tick_pat_advanced_ar_activate" },
    { id = "balthazar_radio", uses = { { "item_use_balthazar_radio_false_balthazar_radio_true", ccb.content.text("Use radio") } } },
    { id = "migo_bio_tech", uses = { { "item_use_migo_bio_tech_interest_slight_migo_bio_tech_interest_intense", ccb.content.text("Activate"), ccb.content.text("Touch the opening.") } } },
    { id = "hair_dye_kit", uses = { { "item_use_use_hair_dye_kit", ccb.content.text("Activate"), ccb.content.text("Dye your hair") } } },
    { id = "ar_glasses_advanced_pat", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Hail Pat on the radio") } } },
    { id = "ar_glasses_advanced_pat_on", uses = { { "item_use_robofac_pat_chatting_on_radio", ccb.content.text("Hail Pat on the radio") } }, tick = "item_tick_pat_ar_activate" },
    { id = "string_dimension_phase_immersion_suit", uses = { { "item_use_string_dimension_phase_immersion_suit_false_start", ccb.content.text("Turn on") } } },
    { id = "military_papr_mask", uses = { { "item_use_military_papr_mask_to_scba", ccb.content.text("Switch to SCBA mode") } } },
    { id = "military_papr_mask_asr", uses = { { "item_use_military_scba_mask_to_papr", ccb.content.text("Switch to PAPR mode") } } },
    { id = "military_papr_mask_gasmask", uses = { { "item_use_military_filter_mask_to_papr", ccb.content.text("Switch to PAPR mode") } } },
    { id = "integrated_pat_transponder_on", tick = "item_tick_pat_advanced_ar_activate" },
}

for i = 1, #ITEM_BINDINGS do
    local spec = ITEM_BINDINGS[i]
    local item = ccb.content.Item { id = spec.id, copy_from = spec.id }
    if spec.uses then
        for j = 1, #spec.uses do
            local u = spec.uses[j]
            item:on_use(u[1], u[2], u[3])
        end
    end
    if spec.tick then
        item:on_tick(spec.tick)
    end
    ccb.content.replace(item)
end
