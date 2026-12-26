-- Matrix awakening, nether crystal proximity effects, and force-field device hooks.

local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local weighted = require("logic.shared.weighted")

local OBSERVED_OUTCOMES = {
    {
        weight = 1,
        run = "mom:psionic_learning.observed_effect_hearing_sounds",
    },
}

local function find_nearby_nether_crystal(actor, followup_hook)
    local pos = helpers.find_location(actor, {
        wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_nether_crystal_structure") },
        wopts = { target_min_radius = 0, target_max_radius = 6 },
    })
    if not pos then
        return false
    end
    helpers.set_var(actor, "near_nether_crystal_coordinate_check", pos)
    hooks.call(followup_hook, { actor = actor })
    return true
end

hooks.define({
    id = "mom:matrix_awakening.check_near_nether_crystal_recurring",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return find_nearby_nether_crystal(actor, "mom:matrix_awakening.check_near_nether_crystal_followup")
    end,
})

hooks.define({
    id = "mom:matrix_awakening.check_near_nether_crystal_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        hooks.schedule(
            1800,
            "mom:matrix_awakening.check_near_nether_crystal_followup_2",
            { actor = actor },
            actor and { scope = "character", actor = actor } or nil
        )
        return true
    end,
})

hooks.define({
    id = "mom:matrix_awakening.check_near_nether_crystal_followup_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return find_nearby_nether_crystal(actor, "mom:matrix_awakening.check_near_nether_crystal_effects")
    end,
})

hooks.define({
    id = "mom:matrix_awakening.observed_side_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.effect_intensity(actor, "psi_nether_attention") == 1 then
            weighted.pick_and_run(OBSERVED_OUTCOMES, actor, p, hooks)
        end
        return true
    end,
})

hooks.define({
    id = "mom:matrix_awakening.check_near_nether_crystal_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "psi_nether_attention") then
            hooks.call("mom:matrix_awakening.observed_side_effects", { actor = actor })
            return true
        end
        hooks.call("mom:nether_attunement.psionics_nether_area_attention_check", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:matrix_awakening.force_field_generator_activation_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.rand_float(0, 99) >= 3 then
            helpers.consume_item(actor, "matrix_crystal_drained", 1, 0)
            helpers.msg("The matrix crystal cracks into pieces as the device activates!", "mixed", actor)
            helpers.add_effect(actor, "force_field_generated", 2 * helpers.rand_float(1, 6))
            return true
        end
        helpers.msg("The device makes a whining sound and there is a sharp smell of burnt plastic!", "bad", actor)
        helpers.consume_item(actor, "matrix_crystal_drained", 1, 0)
        helpers.consume_item(actor, "force_field_generator", 1, 0)
        helpers.spawn_item(actor, "force_field_generator_broken", 1, false, false, nil)
        return false
    end,
})

hooks.define({
    id = "mom:matrix_awakening.force_field_generator_activation",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_items(actor, "matrix_crystal_drained", 1, 0) then
            hooks.call("mom:matrix_awakening.force_field_generator_activation_2", { actor = actor })
            return true
        end
        helpers.msg("Without a matrix crystal to power it, flipping the toggle does nothing.", "bad", actor)
        return false
    end,
})

local function crystal_warning_action(held, spec)
    return function(p)
        local actor = helpers.resolve_actor(p)
        local flag = held and 1 or 0
        if not helpers.has_effect(actor, "effect_in_the_nether_warning_timer") then
            helpers.add_effect(actor, "effect_in_the_nether_warning_timer", 7200)
            helpers.msg(spec.msg, "mixed", actor)
            helpers.set_var(actor, "using_appropriate_matrix_crystal_for_dissipation", flag)
            return true
        end
        helpers.set_var(actor, "using_appropriate_matrix_crystal_for_dissipation", flag)
        return false
    end
end

hooks.define({
    id = "mom:matrix_awakening.powers_in_nether_holding_matrix_crystal_warning",
    kind = "action",
    params = { actor = "creature?" },
    run = crystal_warning_action(true, { msg = "As you unleash your powers, you feel a strange fluctuation in the energies, but the matrix crystal you're holding seems to dissipate it.  Still, there's something odd about this place." }),
})

hooks.define({
    id = "mom:matrix_awakening.powers_in_nether_not_holding_matrix_crystal_warning",
    kind = "action",
    params = { actor = "creature?" },
    run = crystal_warning_action(false, { msg = "As you unleash your powers, you feel a strange fluctuation in the energies.  There's something odd about this place." }),
})
