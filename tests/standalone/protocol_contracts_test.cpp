#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>

#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"

namespace
{

void test_play_commands()
{
    using namespace ccb::protocol;

    static_assert( std::variant_size_v<play_command_payload> == 12 );

    const move_rel_cmd default_move;
    assert( default_move.dx == 0 && default_move.dy == 0 && default_move.dz == 0 );

    const pickup_items_cmd default_pickup;
    assert( default_pickup.count == 1 );
    assert( default_pickup.item_id.empty() );

    const drop_item_cmd default_drop;
    assert( default_drop.count == 1 );

    const wear_item_cmd default_wear;
    assert( default_wear.wear );

    const wield_item_cmd wield{ "crowbar" };
    assert( wield.item_id == "crowbar" );

    const interact_tile_cmd interact{ world_coord{ 3, 4, 0 } };
    assert( interact.target == ( world_coord{ 3, 4, 0 } ) );

    const use_item_cmd use{ "bandage", world_target{ actor_handle{ 7 } } };
    assert( use.item_id == "bandage" );
    assert( std::holds_alternative<actor_handle>( use.target ) );

    const melee_attack_cmd melee{ world_coord{ 1, 2, 0 }, "tec_feint" };
    assert( melee.technique_id == "tec_feint" );

    const fire_weapon_cmd default_fire;
    assert( default_fire.burst == 1 );

    const throw_item_cmd thrown{ "rock", world_coord{ 5, 6, 0 } };
    assert( thrown.item_id == "rock" );

    const craft_recipe_cmd default_craft;
    assert( default_craft.batch == 1 );

    const dialogue_select_cmd default_dialogue;
    assert( default_dialogue.session_id == 0 );
    assert( default_dialogue.response_index == 0 );

    const play_command_envelope default_env;
    assert( default_env.sequence == 0 );
    assert( !default_env.actor.is_valid() );
    assert( default_env.authority == command_authority::player );
    assert( std::holds_alternative<move_rel_cmd>( default_env.payload ) );

    const play_command_envelope env{
        42,
        actor_handle{ 101 },
        command_authority::script_director,
        move_rel_cmd{ 1, -1, 0 }
    };
    assert( env.sequence == 42 );
    assert( env.actor == ( actor_handle{ 101 } ) );
    assert( env.authority == command_authority::script_director );
    assert( std::get<move_rel_cmd>( env.payload ).dx == 1 );
    assert( std::get<move_rel_cmd>( env.payload ).dy == -1 );
}

void test_zeus_commands()
{
    using namespace ccb::protocol;

    static_assert( std::variant_size_v<zeus_command_payload> == 11 );

    const spawn_entity_cmd default_spawn;
    assert( default_spawn.kind == entity_kind::monster );
    assert( default_spawn.count == 1 );
    assert( default_spawn.radius == 3 );

    const delete_entity_cmd default_del;
    assert( default_del.radius == 0 );
    assert( std::holds_alternative<std::monostate>( default_del.target ) );

    const teleport_entity_cmd tp{
        world_target{ entity_handle{ entity_kind::monster, 9, 1 } },
        world_coord{ 10, 20, 0 }
    };
    assert( tp.destination == ( world_coord{ 10, 20, 0 } ) );

    const set_terrain_brush_cmd brush{
        world_coord{ 0, 0, 0 },
        world_coord{ 4, 4, 0 },
        "t_grass",
        "f_chair"
    };
    assert( brush.terrain_id == "t_grass" );
    assert( brush.furniture_id == "f_chair" );

    const stamp_blueprint_cmd default_stamp;
    assert( default_stamp.rotation_steps == 0 );

    const export_blueprint_cmd exp{
        world_coord{ 1, 1, 0 },
        world_coord{ 2, 2, 0 },
        "bp_outpost"
    };
    assert( exp.blueprint_id == "bp_outpost" );

    const set_ai_order_cmd default_order;
    assert( default_order.order == ai_order_kind::idle );
    assert( default_order.radius == 6 );

    const edit_property_cmd edit{
        world_target{ world_coord{ 2, 3, 0 } },
        "hp",
        "100"
    };
    assert( edit.key == "hp" );
    assert( edit.value_repr == "100" );

    const set_environment_cmd default_env_cmd;
    assert( !default_env_cmd.turn_delta.has_value() );

    const undo_edit_cmd default_undo;
    assert( default_undo.steps == 1 );

    const redo_edit_cmd default_redo;
    assert( default_redo.steps == 1 );

    const zeus_command_envelope default_env;
    assert( default_env.sequence == 0 );
    assert( default_env.authority == command_authority::zeus_gm );
    assert( std::holds_alternative<spawn_entity_cmd>( default_env.payload ) );

    const zeus_command_envelope env{
        7,
        command_authority::dev_mcp,
        set_ai_order_cmd{
            world_target{ actor_handle{ 5 } },
            ai_order_kind::guard_area,
            world_coord{ 12, 13, 0 },
            8,
            "survivors"
        }
    };
    assert( env.sequence == 7 );
    assert( env.authority == command_authority::dev_mcp );
    assert( std::get<set_ai_order_cmd>( env.payload ).order == ai_order_kind::guard_area );
}

void test_ui_model()
{
    using namespace ccb::protocol;

    const prompt_option default_opt;
    assert( default_opt.enabled );

    const prompt_request default_req;
    assert( default_req.prompt_id == 0 );
    assert( default_req.kind == prompt_kind::confirm_yn );

    const prompt_response default_resp;
    assert( default_resp.prompt_id == 0 );
    assert( !default_resp.accepted );
    assert( default_resp.number_value == 0 );

    const inventory_item_view default_item;
    assert( default_item.uid == 0 );
    assert( default_item.parent_uid == 0 );
    assert( default_item.charges == 1 );
    assert( default_item.weight_grams == 0 );
    assert( default_item.volume_ml == 0 );
    assert( !default_item.worn );
    assert( !default_item.wielded );

    const craft_recipe_view default_recipe;
    assert( !default_recipe.craftable );
    assert( default_recipe.time_moves == 0 );

    const dialogue_response_view default_dlg_resp;
    assert( default_dlg_resp.index == 0 );
    assert( default_dlg_resp.enabled );

    ui_panel_state panel;
    assert( panel.pending_prompts.empty() );
    assert( !panel.inventory.has_value() );
    assert( !panel.crafting.has_value() );
    assert( !panel.dialogue.has_value() );

    panel.pending_prompts.push_back( prompt_request{
        11,
        prompt_kind::choose_option,
        "Pick",
        "Choose one",
        { prompt_option{ "a", "Alpha", true } }
    } );
    panel.inventory = inventory_view_model{
        actor_handle{ 1 },
        { inventory_item_view{ 10, 0, "water", "clean water", 2, 500, 500, false, false } }
    };
    panel.crafting = crafting_view_model{
        actor_handle{ 1 },
        { craft_recipe_view{ "makeshift_bandage", "makeshift bandage", "CC_CHEM", true, 300 } }
    };
    panel.dialogue = dialogue_view_model{
        99,
        "Guide",
        "Stay safe.",
        { dialogue_response_view{ 0, "Thanks", true } }
    };
    panel.recent_messages.emplace_back( "Ready." );

    assert( panel.pending_prompts.size() == std::size_t{ 1 } );
    assert( panel.inventory.has_value() );
    assert( panel.crafting.has_value() );
    assert( panel.dialogue.has_value() );
    assert( panel.recent_messages.size() == std::size_t{ 1 } );
}

void test_inspect_schema()
{
    using namespace ccb::protocol;

    static_assert( std::variant_size_v<property_value> == 5 );

    const property_field default_field;
    assert( !default_field.read_only );
    assert( std::holds_alternative<bool>( default_field.value ) );

    const inspect_snapshot snap{
        world_target{ entity_handle{ entity_kind::monster, 33, 2 } },
        "mon_zombie",
        "zombie",
        {
            property_field{ "hp", "HP", "stats", std::int64_t{ 80 }, false },
            property_field{ "speed", "Speed", "stats", 1.0, true },
            property_field{ "pos", "Position", "spatial", world_coord{ 4, 5, 0 }, false }
        }
    };
    assert( snap.type_id == "mon_zombie" );
    assert( snap.fields.size() == std::size_t{ 3 } );
    assert( std::get<std::int64_t>( snap.fields[0].value ) == 80 );
    assert( snap.fields[1].read_only );

    const property_patch patch{ "name", std::string{ "walker" } };
    assert( patch.key == "name" );
    assert( std::get<std::string>( patch.value ) == "walker" );
}

void test_world_view()
{
    using namespace ccb::protocol;

    const tile_cell_view default_tile;
    assert( default_tile.field_intensity == 0 );
    assert( default_tile.light_level == 0 );
    assert( default_tile.seen );

    const dynamic_entity_view default_ent;
    assert( default_ent.hp == 0 );
    assert( default_ent.hp_max == 0 );

    const world_event default_ev;
    assert( default_ev.seq == 0 );
    assert( default_ev.kind == world_event_kind::entity_moved );
    assert( default_ev.magnitude == 0 );

    world_view_snapshot snap;
    assert( snap.turn == 0 );
    assert( snap.radius == 8 );
    assert( snap.mode == controller_mode::attached_actor );
    assert( !snap.active_actor.is_valid() );

    snap.tiles.push_back( tile_cell_view{
        world_coord{ 0, 0, 0 }, "t_dirt", "f_null", "fd_null", 0, 128, true
    } );
    snap.entities.push_back( dynamic_entity_view{
        entity_handle{ entity_kind::character, 1, 1 },
        "avatar",
        "Survivor",
        world_coord{ 0, 0, 0 },
        84,
        84,
        "your_followers"
    } );
    snap.events.push_back( world_event{
        1,
        world_event_kind::controller_changed,
        world_target{ actor_handle{ 1 } },
        world_target{},
        world_coord{ 0, 0, 0 },
        world_coord{ 0, 0, 0 },
        0,
        "possess",
        "Attached"
    } );

    assert( snap.tiles.size() == std::size_t{ 1 } );
    assert( snap.entities.size() == std::size_t{ 1 } );
    assert( snap.events.size() == std::size_t{ 1 } );
}

} // namespace

int main()
{
    test_play_commands();
    test_zeus_commands();
    test_ui_model();
    test_inspect_schema();
    test_world_view();
    return 0;
}
