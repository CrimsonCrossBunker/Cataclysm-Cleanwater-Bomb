#include "domains/character/avatar_action_item_choices.h"
#include "domains/movement/grappling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "activities/player_activity.h"
#include "domains/systems/translation.h"
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "domains/game/action.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/inventory.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/movement/walking.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/creatures/monster_pet_ops.h"

using ccb::domains::character::action_has_pending_choice;
using ccb::domains::character::select_throw_item_choice;

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

void avatar_action::mend( Character &you, item_location loc )
{

    if( you.fine_detail_vision_mod() > 4 ) {
        ccb::sim::messages::push( you.world(),  m_bad, _( "It's too dark to work on mending this." ) );
        return;
    }

    if( !loc ) {
        if( you.is_armed() ) {
            loc = you.get_wielded_item();
        } else {
            ccb::sim::messages::push( you.world(),  m_info, _( "You're not wielding anything." ) );
            return;
        }
    }

    if( you.has_item( *loc ) ) {
        ccb::domains::character::mend_item( you,  item_location( loc ) );
    }
}

bool avatar_action::eat_here( Character &you )
{
    map &here = you.active_map();
    ccb::sim::WorldRuntime *const rt = you.world();
    return ( rt != nullptr && rt->mp_hooks() != nullptr &&
             rt->mp_hooks()->is_client_mode( *rt ) ) ?
           select_client_ground_food( you, here ) :
           start_ground_food( you, here );
}

void avatar_action::eat( Character &you, item_location &loc )
{
    map &here = you.active_map();

    if( !loc ) {
        you.cancel_activity();
        ccb::sim::messages::push( you.world(),  _( "Never mind." ) );
        return;
    }
    ccb::sim::WorldRuntime *const rt = you.world();
    if( rt == nullptr || rt->mp_hooks() == nullptr ||
        !rt->mp_hooks()->is_client_mode( *rt ) ) {
        loc.overflow( here );
        you.inventory_state().last_item = loc->typeId();
    }
    start_item_consumption( you, loc, true );
}

void avatar_action::eat_or_use( Character &you, item_location loc )
{
    if( loc && ccb::domains::items::is_medical_tool( *( loc ) ) ) {
        avatar_action::use_item( you, loc, "heal" );
    } else {
        avatar_action::eat( you, loc );
    }
}


static void update_lum( map &here, item_location loc, bool add )
{
    switch( loc.where() ) {
        case item_location::type::map:
            ccb::domains::maps::update_lum( here, loc, add );
            break;
        default:
            break;
    }
}

// Returns false if gun management handled or prompt cancelled, true to proceed with activation.
static bool resolve_gun_use_choice( Character &you, item_location &loc, const std::string &method )
{
    if( !loc->is_gun() || loc->is_gunmod() || !method.empty() ) {
        return true;
    }
    bool manage = true;
    if( loc->type->has_use() || ccb::domains::items::has_relic_activation( *( loc ) ) ) {
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( 2 );
        options.push_back( { "manage", _( "Manage gun modifications" ), true } );
        options.push_back( { "activate", _( "Activate item" ), true } );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    you.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "item::use_gun_choice", loc->tname(), std::move( options ) ) );
        if( ans == nullptr || ans->cancelled ||
            ( ans->selected_id != "manage" && ans->selected_id != "activate" ) ) {
            return false;
        }
        manage = ans->selected_id == "manage";
    }
    if( manage ) {
        if( avatar_action::check_stealing( you, *loc.get_item() ) && you.world() != nullptr ) {
            auto &ui = ccb::domains::character::world_ui_session( *you.world() );
            ui.reopen_gunmod_loc = loc;
            ui.reopen_gunmod_wait = false;
        }
        return false;
    }
    return true;
}

static bool try_dispatch_client_use_item( Character &you, item_location &loc,
        const std::string &method, std::string &selected_method )
{
    ccb::sim::WorldRuntime *const rt = you.world();
    const auto *const mp_hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    const bool client_mode = mp_hooks != nullptr && mp_hooks->is_client_mode( *rt );
    if( !client_mode ) {
        return false;
    }
    if( loc->is_craft() ) {
        mp_hooks->client_resume_craft( *rt, loc );
        return true;
    }
    if( method == "heal" && healing_action( loc ) ) {
        select_client_healing( you, loc );
        return true;
    }
    if( ( !loc->is_medication() ||
          ccb::sim::scripting::domain_script_port( rt ).has_platform_item_use_handler(
              loc->typeId().str() ) ) &&
        mp_hooks->client_activate_item( *rt, loc, selected_method, std::nullopt, nullptr ) ) {
        return true;
    }
    if( loc->is_medication() ) {
        start_item_consumption( you, loc );
        return true;
    }
    return false;
}

static bool confirm_and_short_wet_item( Character &you, item_location &loc )
{
    if( !loc->wetness || !loc->has_flag( flag_WATER_BREAK_ACTIVE ) ) {
        return true;
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                you.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "item::use_wet",
                    _( "This item is still wet and it will break if you turn it on.  Proceed?" ) ) );
    if( ans != nullptr && ans->confirmed && !ans->cancelled ) {
        loc->deactivate();
        if( !ccb::domains::items::has_fault_of_type( *loc, "wet" ) ) {
            ccb::domains::items::set_random_fault_of_type( *( loc.get_item() ), "wet", true );
        }
        // An electronic item in water is also shorted.
        if( loc->has_flag( flag_ELECTRONIC ) &&
            !ccb::domains::items::has_fault_of_type( *loc, "shorted" ) ) {
            ccb::domains::items::set_random_fault_of_type( *( loc.get_item() ), "shorted", true );
        }
        return true;
    }
    return false;
}

static bool obtain_item_for_use( Character &you, item_location &loc,
                                 item_pocket *&parent_pocket, bool &use_in_place,
                                 bool &on_person, int &pre_obtain_moves )
{
    if( loc->has_flag( flag_ALLOWS_REMOTE_USE ) || you.is_worn( *loc ) ) {
        use_in_place = true;
        // Activate holster on map only if hands are free.
    } else if( you.can_wield( *loc ).success() && ccb::domains::items::is_holster( *( loc ) ) &&
               !loc.held_by( you ) ) {
        use_in_place = true;
        // Adjustment because in player::wield_contents this amount is refunded.
        you.mod_moves( -loc.obtain_cost( you ) );
    } else {
        item_location::type loc_where = loc.where_recursive();
        std::string const name = loc->display_name();
        if( loc_where != item_location::type::character ) {
            pre_obtain_moves = -1;
            on_person = false;
        }

        // Get the parent pocket before the item is obtained.
        if( loc.has_parent() ) {
            parent_pocket = loc.parent_pocket();
        }

        loc = loc.obtain( you, 1 );

        if( parent_pocket ) {
            parent_pocket->on_contents_changed();
        }
        if( pre_obtain_moves == -1 ) {
            pre_obtain_moves = you.get_moves();
        }
        if( !loc ) {
            you.add_msg_if_player( _( "Couldn't pick up the %s." ), name );
            return false;
        }
        if( loc_where != item_location::type::character ) {
            you.add_msg_if_player( _( "You pick up the %s." ), name );
        }
    }
    return true;
}

void avatar_action::use_item( Character &you, item_location &loc, std::string const &method )
{
    map &here = you.active_map();
    std::string selected_method = method;

    if( you.has_effect( effect_incorporeal ) ) {
        you.add_msg_if_player( m_bad, _( "You can't use anything while incorporeal." ) );
        return;
    }

    // Some items may be used without being picked up first
    bool use_in_place = false;

    if( !loc ) {
        loc = select_throw_item_choice( you, here );
        if( !loc ) {
            return;
        }
    }

    if( !resolve_gun_use_choice( you, loc, method ) ) {
        return;
    }

    if( ccb::domains::items::is_toolmod( *loc ) &&
        ( method.empty() || method == "TOOLMOD_ATTACH" ) ) {
        const ret_val<void> source_check = iuse::can_attach_toolmod( loc );
        if( !source_check.success() ) {
            you.add_msg_if_player( m_info, "%s", source_check.str() );
            return;
        }
    }

    // Submit the original source before obtain/overflow can mutate the replica.
    // Native medication use already follows the consumption activity path.
    static const itype_id itype_disassembly( "disassembly" );
    if( loc->typeId() == itype_disassembly &&
        ( selected_method.empty() || selected_method == "DISASSEMBLE" ) ) {
        if( !ccb::domains::character::cant_do_mounted( you ) ) {
            ccb::domains::character::disassemble( you, loc, false );
        }
        return;
    }
    if( try_dispatch_client_use_item( you, loc, method, selected_method ) ) {
        return;
    }

    if( !avatar_action::check_stealing( you, *loc.get_item() ) ) {
        return;
    }

    if( !confirm_and_short_wet_item( you, loc ) ) {
        return;
    }

    loc.overflow( here );

    item_pocket *parent_pocket = nullptr;
    bool on_person = true;
    int pre_obtain_moves = you.get_moves();
    if( !obtain_item_for_use( you, loc, parent_pocket, use_in_place, on_person, pre_obtain_moves ) ) {
        return;
    }

    if( use_in_place ) {
        update_lum( here, loc, false );
        you.use( loc, pre_obtain_moves, selected_method );
        if( action_has_pending_choice( you.world() ) ) {
            you.set_moves( pre_obtain_moves );
            return;
        }
        if( loc ) {
            update_lum( here, loc, true );
            loc.make_active();
        }
    } else {
        you.use( loc, pre_obtain_moves, selected_method );
        if( action_has_pending_choice( you.world() ) ) {
            you.set_moves( pre_obtain_moves );
            return;
        }

        if( parent_pocket && on_person && parent_pocket->will_spill() ) {
            parent_pocket->handle_liquid_or_spill( you, loc.parent_item().get_item() );
        }
    }
    if( loc ) {
        loc.on_contents_changed();
    }

    you.body_state().recoil = MAX_RECOIL;

    you.invalidate_crafting_inventory();
}
