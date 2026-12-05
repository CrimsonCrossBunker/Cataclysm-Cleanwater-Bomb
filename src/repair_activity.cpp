#include "repair_activity.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "activities/repair_item_activity.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "line.h"
#include "units.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "character_action_guard.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "iuse_actor.h"
#include "json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "map.h"
#include "mp_inventory_activity.h"
#include "mp_client_conn.h"
#include "player_activity.h"
#include "rng.h"
#include "skill.h"
#include "string_formatter.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "veh_type.h"
#include "vpart_range.h"
#include "vpart_position.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}

static const ammotype ammo_battery( "battery" );

using I = std::underlying_type_t<repair_repeat>;
constexpr bool operator>=( const I &lhs, const repair_repeat &rhs )
{
    return lhs >= static_cast<I>( rhs );
}

constexpr bool operator<=( const I &lhs, const repair_repeat &rhs )
{
    return lhs <= static_cast<I>( rhs );
}

constexpr I operator-( const repair_repeat &lhs, const repair_repeat &rhs )
{
    return static_cast<I>( lhs ) - static_cast<I>( rhs );
}

repair_repeat repeat_menu( const std::string &title, repair_repeat last_selection,
                           const bool can_refit )
{
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = title;
    cfg.initial_selected = last_selection - repair_repeat::ONCE;

    const std::vector<ccb::sim::prompts::PromptMenuOption> opts = {
        {
            static_cast<int>( repair_repeat::ONCE ), "once",
            can_refit ? _( "Attempt to refit or repair once" ) : _( "Attempt to repair once" ), true, '1'
        },
        {
            static_cast<int>( repair_repeat::FULL ), "full",
            can_refit ? _( "Repeat until refitted and fully repaired" ) : _( "Repeat until fully repaired" ),
            true, '2'
        },
        {
            static_cast<int>( repair_repeat::EVENT ), "event",
            can_refit ? _( "Refit or repair until success/failure/level up" ) :
            _( "Repair until success/failure/level up" ), true, '3'
        },
        {
            static_cast<int>( repair_repeat::REFIT_ONCE ), "refit_once",
            _( "Attempt to refit once" ), can_refit, '4'
        },
        {
            static_cast<int>( repair_repeat::REFIT_FULL ), "refit_full",
            _( "Repeat until refitted" ), can_refit, '5'
        },
        {
            static_cast<int>( repair_repeat::INIT ), "init",
            _( "Back to item selection" ), true, '6'
        }
    };

    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "repair_activity::repeat_menu", cfg, opts );

    if( ret >= repair_repeat::INIT && ret <= repair_repeat::REFIT_FULL ) {
        return static_cast<repair_repeat>( ret );
    }

    return repair_repeat::CANCEL;
}

bool repeating( int value )
{
    return value == static_cast<int>( repair_repeat::ONCE ) ||
           value == static_cast<int>( repair_repeat::FULL ) ||
           value == static_cast<int>( repair_repeat::EVENT ) ||
           value == static_cast<int>( repair_repeat::REFIT_ONCE ) ||
           value == static_cast<int>( repair_repeat::REFIT_FULL );
}

bool refitting( int value )
{
    return value == static_cast<int>( repair_repeat::REFIT_ONCE ) ||
           value == static_cast<int>( repair_repeat::REFIT_FULL );
}

const repair_item_actor *repair_method( const item &tool, const std::string &method )
{
    const use_function *use = tool.get_use( method );
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    return actor ? actor->get_repair_item_actor() : nullptr;
}

bool supplies( const vehicle &target, const vehicle_part &part, const repair_tool_source &source )
{
    if( part.removed || !part.is_available() || part.get_base().uid().get_value() != source.part ) {
        return false;
    }
    if( source.installed_tool ) {
        const auto &tools = target.get_tools( part );
        return std::any_of( tools.begin(), tools.end(), [&]( const item & tool ) {
            return tool.uid().get_value() == source.installed_tool && tool.typeId().str() == source.tool;
        } );
    }
    const auto tools = part.info().get_pseudo_tools();
    return std::any_of( tools.begin(), tools.end(), [&]( const auto & tool ) {
        return tool.first.str() == source.tool;
    } );
}

bool hardware_present( const vehicle &target, const repair_tool_source &source )
{
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.pos_abs() == source.position && supplies( target, part.part(), source ) ) {
            return true;
        }
    }
    return false;
}

struct prepared_tool {
    item_location portable;
    std::unique_ptr<item> proxy;
    item *tool = nullptr;
    const repair_item_actor *action = nullptr;
    int initial_ammo = 0;
    itype_id fuel;
    std::map<std::string, multimag_pocket_state> bindings;
};

std::optional<prepared_tool> prepare_tool( Character &who, const repair_tool_source &source )
{
    if( who.is_dead_state() || source.method.empty() ) {
        return std::nullopt;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    map &here = target_map( who );
    prepared_tool result;
    if( source.vehicle_id ) {
        vehicle *target = vehicle::find_vehicle_by_uid( here, source.vehicle_id );
        const itype_id type( source.tool );
        if( !target || !type.is_valid() || who.pos_abs().z() != source.position.z() ||
            rl_dist( who.pos_abs(), source.position ) > 1 || !hardware_present( *target, source ) ) {
            return std::nullopt;
        }
        result.proxy = std::make_unique<item>( type, calendar::now( who.world() ) );
        result.tool = result.proxy.get();
        if( ccb::domains::items::uses_firing_requirements( *(result.tool) ) ) {
            result.tool->set_flag( flag_PSEUDO );
            result.bindings = vehicle::prepare_multimag_pockets( *target, here, *result.tool );
            if( target->is_locked && std::any_of( result.bindings.begin(), result.bindings.end(),
            []( const auto & binding ) {
            return binding.second.kind == multimag_pocket_state::source_kind::BATTERY;
        } ) ) {
                return std::nullopt;
            }
        } else {
            result.fuel = ccb::domains::vehicles::interaction::tool_ammo_available( *(target),  here, type ).first;
            if( target->is_locked && !result.fuel.is_null() &&
                result.fuel->ammo->type == ammotype( "battery" ) ) {
                return std::nullopt;
            }
            result.initial_ammo = ccb::domains::vehicles::interaction::prepare_tool( *(target),  here, *result.tool );
        }
    } else {
        result.portable = resolve_item_source( who, here, source.portable );
        if( !result.portable || result.portable->is_broken() ||
            !result.portable->is_owned_by( who, true ) ||
            result.portable->typeId().str() != source.tool ) {
            return std::nullopt;
        }
        result.tool = ccb::domains::items::get_usable_item( *(result.portable),  source.method );
    }
    result.action = result.tool ? repair_method( *result.tool, source.method ) : nullptr;
    if( !result.action || !result.action->can_use_tool( who, *result.tool, false ) ) {
        return std::nullopt;
    }
    return result;
}

item_location resolve_repair_workpiece( Character &who, const item_source &source,
                                        const std::optional<item_repair::repair_target> &preferred )
{
    map &here = target_map( who );
    if( preferred && preferred->matches( source ) ) {
        return item_repair::resolve_target( who, here, *preferred );
    }
    item_location target = resolve_item_source( who, here, source );
    return target && target->is_owned_by( who, true ) ? target : item_location::nowhere;
}

item_location repair_target( Character &who, const repair_activity_choice &choice,
                             const prepared_tool &tool,
                             const std::optional<item_repair::repair_target> &preferred )
{
    item_location target = resolve_repair_workpiece( who, choice.target, preferred );
    if( !repeating( choice.repeat ) || !target || target.get_item() == tool.tool ||
        !tool.action->can_repair_target( who, *target, false, true ) ||
        !tool.action->handle_components( who, *target, false, true, true, &choice.material ) ||
        ( refitting( choice.repeat ) &&
          ( !target->has_flag( flag_VARSIZE ) || target->has_flag( flag_FIT ) ) ) ) {
        return item_location::nowhere;
    }
    return target;
}

std::optional<repair_tool_source> mounted_source( vehicle &target, const tripoint_abs_ms &position,
        const itype_id &type, const std::string &method )
{
    repair_tool_source result;
    result.vehicle_id = target.uid().get_value();
    result.position = position;
    result.tool = type.str();
    result.method = method;
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.pos_abs() != position || !part.part().is_available() ) {
            continue;
        }
        result.part = part.part().get_base().uid().get_value();
        result.installed_tool = 0;
        if( supplies( target, part.part(), result ) ) {
            return result;
        }
        for( const item &installed : target.get_tools( part.part() ) ) {
            if( installed.typeId() == type ) {
                result.installed_tool = installed.uid().get_value();
                return result;
            }
        }
    }
    return std::nullopt;
}
} // namespace

repair_repeat query_repair_repeat( Character &who, const item &tool, const item &fix,
                                   const repair_item_actor &actor, repair_repeat previous )
{
    map &here = target_map( who );
    const bool can_refit = fix.has_flag( flag_VARSIZE ) && !fix.has_flag( flag_FIT );
    const int level = who.get_skill_level( actor.used_skill );
    repair_item_actor::repair_type action_type = actor.default_action( who, fix, level );
    if( action_type == repair_item_actor::RT_NOTHING ) {
        who.add_msg_if_player( _( "You won't learn anything more by doing that." ) );
    }

    const std::pair<float, float> chance = actor.repair_chance( who, fix, action_type );
    if( chance.first <= 0.0f ) {
        action_type = repair_item_actor::RT_PRACTICE;
    }

    std::string title = string_format( _( "%s %s\n" ),
                                       repair_item_actor::action_description( action_type ),
                                       fix.tname() );
    ammotype current_ammo;
    std::string ammo_name;
    if( tool.has_flag( flag_USE_UPS ) || ccb::domains::items::has_link_data( tool ) ) {
        ammo_name = _( "battery" );
        current_ammo = ammo_battery;
    } else if( tool.has_flag( flag_USES_BIONIC_POWER ) ) {
        ammo_name = _( "bionic power" );

    } else {
        const itype_id ammo_id = tool.ammo_current().is_null()
                                 ? tool.ammo_default() : tool.ammo_current();
        if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of( ammo_id ) ) {
            current_ammo = *at;
        }
        ammo_name = item::nname( tool.ammo_current() );
    }

    int ammo_remaining = ccb::domains::items::ammo_remaining_linked( tool,  here, &who );

    std::set<itype_id> valid_entries = actor.get_valid_repair_materials( fix );
    const temp_crafting_inventory &crafting_inv = who.crafting_inventory();
    std::function<bool( const item & )> filter;
    if( fix.is_filthy() ) {
        filter = []( const item & component ) {
            return ccb::domains::items::allow_crafting_component( component );
        };
    } else {
        filter = is_crafting_component;
    }
    std::vector<std::string> material_list;
    for( const auto &component_id : valid_entries ) {
        if( item::count_by_charges( component_id ) ) {
            if( crafting_inv.has_charges( component_id, 1 ) ) {
                material_list.push_back( string_format( _( "%s (%d)" ), item::nname( component_id ),
                                                        crafting_inv.charges_of( component_id ) ) );
            }
        } else if( crafting_inv.has_amount( component_id, 1, false, filter ) ) {
            material_list.push_back( string_format( _( "%s (%d)" ), item::nname( component_id ),
                                                    crafting_inv.amount_of( component_id, false ) ) );
        }
    }

    const int per_use = ccb::domains::items::expected_cost_per_use( tool );
    title += tool.is_tool() && tool.has_flag( flag_USES_NEARBY_AMMO )
             ? string_format( _( "Charges: <color_light_blue>%d</color> %s (%d per use)\n" ),
                              ammo_remaining,
                              ammo_name,
                              per_use )
             : string_format( _( "Charges: <color_light_blue>%d/%d</color> %s (%d per use)\n" ),
                              ammo_remaining,
                              ccb::domains::items::ammo_capacity( tool, current_ammo, true, who.world() ),
                              ammo_name,
                              per_use );
    title += string_format( _( "Materials available: %s\n" ), string_join( material_list, ", " ) );
    title += string_format( _( "Skill used: <color_light_blue>%s (%d)</color>\n" ),
                            actor.used_skill.obj().name(), level );
    title += string_format( _( "Success chance: <color_light_blue>%.1f</color>%%\n" ),
                            100.0f * chance.first );
    title += string_format( _( "Damage chance: <color_light_blue>%.1f</color>%%" ),
                            100.0f * chance.second );

    return repeat_menu( title, previous, can_refit );
}

void repair_tool_source::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "portable", portable );
    out.member( "vehicle", vehicle_id );
    out.member( "part", part );
    out.member( "installed", installed_tool );
    out.member( "position", position );
    out.member( "tool", tool );
    out.member( "method", method );
    out.end_object();
}

void repair_tool_source::deserialize( const JsonObject &data )
{
    data.read( "portable", portable, true );
    data.read( "vehicle", vehicle_id, true );
    data.read( "part", part, true );
    data.read( "installed", installed_tool, true );
    data.read( "position", position, true );
    data.read( "tool", tool, true );
    data.read( "method", method, true );
}

void repair_activity_choice::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "target", target );
    out.member( "repeat", repeat );
    out.member( "material", material );
    if( change_target ) {
        out.member( "change_target", change_target );
    }
    out.end_object();
}

void repair_activity_choice::deserialize( const JsonObject &data )
{
    data.read( "target", target, true );
    data.read( "repeat", repeat, true );
    data.read( "material", material, true );
    change_target = data.get_bool( "change_target", false );
}

const activity_id &repair_activity_actor::get_type() const
{
    static const activity_id id( "ACT_REPAIR_ITEM" );
    return id;
}

void repair_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = act.moves_left = 1;
}

void repair_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( waiting ) {
        act.moves_left = 1;
        ccb::sim::WorldRuntime *const wr = who.world();
        if( wr != nullptr &&
            ( wr->multiplayer_session() == nullptr ||
              !cata_mp::is_client_mode( *wr->multiplayer_session() ) ) &&
            wr->primary_avatar() != nullptr && &who == &wr->u() ) {
            run_local( who );
        } else {
            who.set_moves( 0 );
        }
        return;
    }
    // Preserve native vision/exertion-adjusted progress. Resource and target
    // validation happens before choosing and immediately before each attempt.
    advance_repair_item_moves( act, who );
}

bool repair_activity_actor::apply_choice( Character &who, const repair_activity_choice &selected )
{
    const bool changing = preferred_target && !preferred_target->matches( selected.target );
    if( !waiting || ( changing && !selected.change_target ) ) {
        return false;
    }
    auto tool = prepare_tool( who, source );
    if( !tool || !repair_target( who, selected, *tool, preferred_target ) ) {
        return false;
    }
    if( changing ) {
        preferred_target.reset();
    } else if( preferred_target && preferred_target->source.kind == "vehicle_part" ) {
        auto authorized = *preferred_target;
        if( !item_repair::authorize_vehicle_work( who, target_map( who ), authorized ) ) {
            return false;
        }
        tool = prepare_tool( who, source );
        if( !tool || !repair_target( who, selected, *tool, authorized ) ) {
            return false;
        }
        preferred_target = std::move( authorized );
    }
    choice = selected;
    waiting = false;
    who.mind().activity.moves_total = who.mind().activity.moves_left = tool->action->move_cost;
    return true;
}

void repair_activity_actor::finish( player_activity &act, Character &who )
{
    if( waiting || !choice ) {
        act.moves_left = 1;
        return;
    }
    auto tool = prepare_tool( who, source );
    if( !tool ) {
        act.set_to_null();
        return;
    }
    item_location target = repair_target( who, *choice, *tool, preferred_target );
    if( !target ) {
        choice.reset();
        waiting = true;
        act.moves_left = 1;
        return;
    }
    const repair_tool_source saved_source = source;
    const repair_activity_choice selected = *choice;
    const character_action_guard lifetime( who );
    const auto generation = act.identity_generation();
    const int old_level = who.get_skill_level( tool->action->used_skill );
    const auto attempt = tool->action->repair( who, *tool->tool, target,
        refitting( selected.repeat ), &selected.material );
    if( !lifetime ) {
        return;
    }
    // The native handler does not bill a tool that may have been destroyed
    // together with the repaired item containing it.
    if( attempt != repair_item_actor::AS_DESTROYED && attempt != repair_item_actor::AS_CANT &&
        ( tool->proxy || tool->portable ) ) {
        map &here = target_map( who );
        ccb::domains::items::consume_tool_uses( *( tool->tool ),  1, here, who.pos_bub(), &who );
        if( !lifetime ) {
            return;
        }
        if( saved_source.vehicle_id ) {
            vehicle *current = vehicle::find_vehicle_by_uid( here, saved_source.vehicle_id );
            if( current && hardware_present( *current, saved_source ) ) {
                if( ccb::domains::items::uses_firing_requirements( *(tool->tool) ) ) {
                    vehicle::drain_back_multimag( *current, here, *tool->tool, tool->bindings );
                } else {
                    const int spent = tool->initial_ammo - ccb::domains::items::ammo_remaining_linked( *( tool->tool ),
                        here, nullptr );
                    if( spent > 0 && !tool->fuel.is_null() ) {
                        if( tool->fuel->ammo->type == ammotype( "battery" ) ) {
                            ccb::domains::vehicles::power_grid::discharge_battery( *( current ),  here, spent );
                        } else {
                            ccb::domains::vehicles::fuel::drain( *( current ),  here, tool->fuel, spent );
                        }
                    }
                }
            }
        } else {
            tool->portable.on_contents_changed();
        }
    }
    if( who.mind().activity.identity_generation() != generation ) {
        return;
    }
    if( attempt == repair_item_actor::AS_DESTROYED || !prepare_tool( who, source ) ) {
        act.set_to_null();
        return;
    }
    const bool cannot_continue = attempt == repair_item_actor::AS_CANT || !target ||
                                 !tool->action->can_repair_target( who, *target, false, true );
    const bool event = attempt == repair_item_actor::AS_SUCCESS ||
                       attempt == repair_item_actor::AS_FAILURE ||
                       old_level != static_cast<int>( who.get_skill_level( tool->action->used_skill ) );
    const bool can_refit = !cannot_continue && target->has_flag( flag_VARSIZE ) &&
                           !target->has_flag( flag_FIT );
    const auto mode = static_cast<repair_repeat>( selected.repeat );
    waiting = cannot_continue || mode == repair_repeat::ONCE || mode == repair_repeat::REFIT_ONCE ||
              ( mode == repair_repeat::EVENT && event ) ||
              ( mode == repair_repeat::REFIT_FULL && !can_refit );
    if( cannot_continue ) {
        choice.reset();
        preferred_target.reset();
    }
    act.moves_left = waiting ? 1 : tool->action->move_cost;
    ccb::sim::WorldRuntime *const wr = who.world();
    if( waiting && wr != nullptr &&
        ( wr->multiplayer_session() == nullptr ||
          !cata_mp::is_client_mode( *wr->multiplayer_session() ) ) &&
        wr->primary_avatar() != nullptr && &who == &wr->u() ) {
        run_local( who );
    }
}

std::optional<repair_activity_choice> repair_activity_actor::query_choice( Character &who ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    auto tool = prepare_tool( who, source );
    if( !tool ) {
        return std::nullopt;
    }
    const item_source *initial = choice ? &choice->target :
                                 preferred_target ? &preferred_target->source : nullptr;
    item_location target = initial ? resolve_repair_workpiece( who, *initial, preferred_target ) :
                           item_location::nowhere;
    if( !target || !tool->action->can_repair_target( who, *target, false, true ) ) {
        if( preferred_target ) {
            return std::nullopt;
        }
        initial = nullptr;
        target = item_location::nowhere;
    }
    bool change_target = false;
    repair_repeat previous = choice ? static_cast<repair_repeat>( choice->repeat ) :
                             repair_repeat::INIT;
    while( true ) {
        if( !target ) {
            target = item_location();
            ccb::sim::prompts::inv_repair_into( who, tool->action, tool->tool, target );
        }
        if( !target ) {
            return std::nullopt;
        }
        const repair_repeat repeat = query_repair_repeat( who, *tool->tool, *target, *tool->action,
            previous );
        if( repeat == repair_repeat::CANCEL ) {
            return std::nullopt;
        }
        if( repeat == repair_repeat::INIT ) {
            target = item_location::nowhere;
            change_target = true;
            continue;
        }
        const int count = std::max<int>( 1, std::ceil( ccb::domains::items::base_volume( *(target) ) *
            tool->action->cost_scaling / 250_ml ) );
        std::vector<item_comp> alternatives;
        for( const itype_id &type : tool->action->get_valid_repair_materials( *target ) ) {
            alternatives.emplace_back( type, count );
        }
        temp_crafting_inventory nearby;
        nearby.form_from_map( who.pos_bub(), pickup_range, &who );
        const bool filthy = target->is_filthy();
        const auto filter = [filthy]( const item & candidate ) {
            return filthy ? ccb::domains::items::allow_crafting_component( candidate ) : is_crafting_component( candidate );
        };
        const auto material = ccb::domains::character::select_item_component( who,  alternatives, 1, nearby, true, filter );
        if( material.use_from == usage_from::cancel ) {
            return std::nullopt;
        }
        const item_source selected = !change_target && initial ? *initial :
                                     capture_item_source( who, target );
        return repair_activity_choice{ selected, static_cast<int>( repeat ), material, change_target };
    }
}

void repair_activity_actor::run_local( Character &who )
{
    const character_action_guard lifetime( who );
    const auto generation = who.mind().activity.identity_generation();
    const auto selected = query_choice( who );
    if( !lifetime || who.mind().activity.identity_generation() != generation ) {
        return;
    }
    if( !selected || !apply_choice( who, *selected ) ) {
        who.cancel_activity();
    }
}

std::unique_ptr<activity_actor> repair_activity_actor::clone() const
{
    return std::make_unique<repair_activity_actor>( *this );
}

void repair_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "source", source );
    out.member( "choice", choice );
    out.member( "waiting", waiting );
    if( preferred_target ) {
        out.member( "preferred_target", *preferred_target );
    }
    out.end_object();
}

void repair_activity_actor::read( const JsonObject &data )
{
    data.read( "source", source, true );
    data.read( "choice", choice, true );
    data.read( "waiting", waiting, true );
    data.read( "preferred_target", preferred_target );
}

std::unique_ptr<activity_actor> repair_activity_actor::deserialize( JsonValue &data )
{
    auto result = std::make_unique<repair_activity_actor>();
    result->read( data.get_object() );
    return result;
}

bool start_owned_repair( Character &who, item_location tool, const std::string &method,
                         std::optional<item_repair::repair_target> selected )
{
    if( !tool ) {
        return false;
    }
    repair_activity_actor actor;
    actor.source.portable = capture_item_source( who, tool );
    actor.source.tool = tool->typeId().str();
    actor.source.method = method;
    const character_action_guard lifetime( who );
    const auto prepared = prepare_tool( who, actor.source );
    if( !lifetime || !prepared ) {
        return false;
    }
    if( selected ) {
        map &here = target_map( who );
        const item_location target = item_repair::resolve_target( who, here, *selected );
        if( !target || target.get_item() == prepared->tool || target->damage() <= target->degradation() ||
            !can_remove_from_item_pockets( who, tool ) ||
            !prepared->action->can_repair_target( who, *target, false, true ) ) {
            return false;
        }
        actor.preferred_target = std::move( selected );
    }
    player_activity activity{ actor };
    activity.set_execution( activity_execution::authoritative );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.id() == actor.get_type();
}

bool valid_vehicle_repair( Character &who, map &, vehicle &target,
                           const tripoint_abs_ms &position, const repair_tool_source &source )
{
    return source.vehicle_id == target.uid().get_value() && source.position == position &&
           prepare_tool( who, source ).has_value();
}

bool execute_vehicle_repair( Character &who, const repair_tool_source &source )
{
    if( !source.vehicle_id || !prepare_tool( who, source ) ) {
        return false;
    }
    repair_activity_actor actor;
    actor.source = source;
    const character_action_guard lifetime( who );
    who.assign_activity( actor );
    if( lifetime ) {
        who.mind().activity.set_execution( activity_execution::authoritative );
    }
    return true;
}

namespace
{
std::set<std::pair<itype_id, std::string>> repair_tools( const vehicle &target,
        const tripoint_abs_ms &position )
{
    std::set<std::pair<itype_id, std::string>> result;
    const auto add = [&]( const itype_id & type ) {
        for( const auto &method : type->use_methods ) {
            if( method.second.get_actor_ptr() && method.second.get_actor_ptr()->is_repair_actor() ) {
                result.emplace( type, method.first );
            }
        }
    };
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.pos_abs() != position || !part.part().is_available() ) {
            continue;
        }
        for( const auto &tool : part.part().info().get_pseudo_tools() ) {
            add( tool.first );
        }
        for( const item &tool : target.get_tools( part.part() ) ) {
            add( tool.typeId() );
        }
    }
    return result;
}
} // namespace

bool has_vehicle_repair_tool( const vehicle &target, const tripoint_abs_ms &position )
{
    return !repair_tools( target, position ).empty();
}

std::optional<vehicle_control_selection> query_vehicle_repair( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position )
{
    const auto found = repair_tools( target, position );
    const std::vector<std::pair<itype_id, std::string>> options( found.begin(), found.end() );
    if( options.empty() ) {
        return std::nullopt;
    }
    int selected = 0;
    if( options.size() > 1 ) {
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "Select a repair tool" );
        std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
        menu_opts.reserve( options.size() );
        for( size_t i = 0; i < options.size(); ++i ) {
            menu_opts.push_back( {
                static_cast<int>( i ), std::to_string( i ),
                string_format( "%s: %s", options[i].first->nname( 1 ),
                               options[i].first->get_use( options[i].second )->get_name() ),
                true, -1
            } );
        }
        selected = ccb::sim::prompts::choose_gameplay_menu(
                       "repair_activity::query_vehicle_repair", cfg, menu_opts );
    }
    if( selected < 0 || static_cast<size_t>( selected ) >= options.size() ) {
        return std::nullopt;
    }
    auto request = query_vehicle_control( who, here, target, position, "repair" );
    if( request ) {
        request->repair = mounted_source( target, position, options[selected].first,
                                          options[selected].second );
    }
    return request;
}

bool query_mounted_repair( Character &who, const item &tool, const tripoint_bub_ms &position,
                           const std::string &method )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || &who != &wr->u() ) {
        return false;
    }
    map &here = target_map( who );
    const optional_vpart_position part = here.veh_at( position );
    if( !part ) {
        return false;
    }
    auto request = query_vehicle_control( who, here, part->vehicle(), here.get_abs( position ),
                                          "repair" );
    if( !request ) {
        return false;
    }
    request->repair = mounted_source( part->vehicle(), request->position, tool.typeId(), method );
    return request->repair &&
           ( cata_mp::client_vehicle_control( *wr, *request ) ||
             execute_vehicle_control( who, here, *request ) );
}
