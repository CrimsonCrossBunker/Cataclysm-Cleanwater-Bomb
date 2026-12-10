-- Domain EOC handlers: MindOverMatter / eoc_matrix_awakening
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_force_field_generator_activation_2
    local eoc_observed_side_effects

    EOC["EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP_2"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "near_nether_crystal_coordinate_check", nil, nil, { kind = "furniture", id = H.safe_id("furniture", "f_nether_crystal_structure") }, { target_min_radius = 0, target_max_radius = 6 }, nil, false, true, { "EOC_CHECK_NEAR_NETHER_CRYSTAL_EFFECTS" }, {  })
    return true
    end

    EOC["EOC_CHECK_NEAR_NETHER_CRYSTAL_RECURRING"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "near_nether_crystal_coordinate_check", nil, nil, { kind = "furniture", id = H.safe_id("furniture", "f_nether_crystal_structure") }, { target_min_radius = 0, target_max_radius = 6 }, nil, false, true, { "EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP" }, {  })
    return true
    end

    COND["EOC_FORCE_FIELD_GENERATOR_ACTIVATION_2"] = function(ctx)
        return services.random.native_float(0, 99) >= 3
    end

    eoc_force_field_generator_activation_2 = function(ctx)
    if services.random.native_float(0, 99) >= 3 then
        H.consume_item(H.u(ctx), "matrix_crystal_drained", 1, 0)
        services.messages.add(ctx:expand_text(services.translate("The matrix crystal cracks into pieces as the device activates!")), "mixed")
        H.eoc_add_effect(H.u(ctx), "force_field_generated", (2 * services.random.native_float(1, 6)), nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The device makes a whining sound and there is a sharp smell of burnt plastic!")), "bad")
        H.consume_item(H.u(ctx), "matrix_crystal_drained", 1, 0)
        H.consume_item(H.u(ctx), "force_field_generator", 1, 0)
        H.eoc_spawn_item(H.u(ctx), "force_field_generator_broken", 1, false, false, nil)
        return false
    end
    end
    EOC["EOC_FORCE_FIELD_GENERATOR_ACTIVATION_2"] = eoc_force_field_generator_activation_2

    eoc_observed_side_effects = function(ctx)
    do
        local switch_val = H.creature_effect_intensity(H.u(ctx), "psi_nether_attention")
        if switch_val == 1 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_OBSERVED_EFFECT_HEARING_SOUNDS"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        end
    end
    return true
    end
    EOC["EOC_OBSERVED_SIDE_EFFECTS"] = eoc_observed_side_effects

    COND["EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_in_the_nether_warning_timer"))
    end

    EOC["EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_in_the_nether_warning_timer")) then
        H.eoc_add_effect(H.u(ctx), "effect_in_the_nether_warning_timer", 7200, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange fluctuation in the energies, but the matrix crystal you're holding seems to dissipate it.  Still, there's something odd about this place.")), "mixed")
        H.set_var("actor", H.u(ctx), ctx, "using_appropriate_matrix_crystal_for_dissipation", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "using_appropriate_matrix_crystal_for_dissipation", 1)
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_in_the_nether_warning_timer"))
    end

    EOC["EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_in_the_nether_warning_timer")) then
        H.eoc_add_effect(H.u(ctx), "effect_in_the_nether_warning_timer", 7200, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange fluctuation in the energies.  There's something odd about this place.")), "mixed")
        H.set_var("actor", H.u(ctx), ctx, "using_appropriate_matrix_crystal_for_dissipation", 0)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "using_appropriate_matrix_crystal_for_dissipation", 0)
        return false
    end
    end

    EOC["EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP"] = function(ctx)
    do local _t = math.max(1, 1800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP_2", nil) end end
    return true
    end

    COND["EOC_FORCE_FIELD_GENERATOR_ACTIVATION"] = function(ctx)
        return H.char_has_items(H.u(ctx), "matrix_crystal_drained", 1, 0)
    end

    EOC["EOC_FORCE_FIELD_GENERATOR_ACTIVATION"] = function(ctx)
    if H.char_has_items(H.u(ctx), "matrix_crystal_drained", 1, 0) then
        eoc_force_field_generator_activation_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without a matrix crystal to power it, flipping the toggle does nothing.")), "bad")
        return false
    end
    end

    COND["EOC_CHECK_NEAR_NETHER_CRYSTAL_EFFECTS"] = function(ctx)
        return H.has_effect(H.u(ctx), "psi_nether_attention")
    end

    EOC["EOC_CHECK_NEAR_NETHER_CRYSTAL_EFFECTS"] = function(ctx)
    if H.has_effect(H.u(ctx), "psi_nether_attention") then
        eoc_observed_side_effects(H.sub_ctx(ctx))
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_AREA_ATTENTION_CHECK", ctx, nil, nil, nil)
        return false
    end
    end

end
