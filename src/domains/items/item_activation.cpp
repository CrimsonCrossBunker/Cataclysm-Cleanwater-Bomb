#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_query_ops.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"

void salvage_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "target", target );
    out.member( "type", type );
    out.member( "allow_equipped", allow_equipped );
    out.member( "allow_theft", allow_theft );
    out.end_object();
}

void salvage_selection::deserialize( const JsonObject &data )
{
    data.read( "target", target, true );
    data.read( "type", type, true );
    data.read( "allow_equipped", allow_equipped );
    data.read( "allow_theft", allow_theft );
}

void lumber_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "log", log );
    out.member( "allow_theft", allow_theft );
    out.end_object();
}

void lumber_selection::deserialize( const JsonObject &data )
{
    data.read( "log", log, true );
    data.read( "allow_theft", allow_theft );
}

bool supports_owned_item_activation( const item &source, const std::string &method )
{
    if( method.empty() ) {
        return ccb::sim::scripting::active_domain_script_port().has_platform_item_use_handler(
                   source.typeId().str() );
    }
    const item *used = ccb::domains::items::get_usable_item( source,  method );
    const use_function *use = used ? used->type->get_use( method ) : nullptr;
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    item_activation_choices empty_choices;
    return actor && ( actor->supports_owned_activation() ||
                      actor->valid_activation_choices( empty_choices, calendar::now( nullptr ) ) );
}

bool query_item_activation_choices( const item_location &location, const std::string &method,
                                    item_activation_choices &choices )
{
    if( !location ) {
        return false;
    }
    const item &source = *location;
    choices = {};
    if( method.empty() ) {
        return supports_owned_item_activation( source, method );
    }
    ccb::sim::WorldRuntime *const wr = location.world();
    if( method == "LUMBER" ) {
        return wr != nullptr && wr->primary_avatar() != nullptr &&
               query_lumber_choices( wr->u(), choices );
    }
    if( method == "link_up" ) {
        if( wr == nullptr || wr->primary_avatar() == nullptr ||
            wr->active_map_context() == nullptr ) {
            return false;
        }
        const use_function *use = source.type->get_use( method );
        const iuse_actor *link = use ? use->get_actor_ptr() : nullptr;
        cable_link_selection selection;
        Character &you = wr->u();
        map &here = ( you.world() != nullptr && you.world()->active_map_context() != nullptr )
                    ? you.world()->current_map()
                    : wr->current_map();
        if( !link || !link->query_cable_link_choices( you, here, location, selection ) ) {
            return false;
        }
        choices.cable_link = selection;
        return true;
    }
    if( method == "REMOTEVEH" ) {
        return wr != nullptr && wr->primary_avatar() != nullptr &&
               query_remote_vehicle_choices( wr->u(), source, choices );
    }
    if( method == "RADIOCONTROL" ) {
        const int choice = iuse::query_radiocontrol(
                               ( wr != nullptr && wr->primary_avatar() != nullptr ) ? &wr->u() : nullptr,
                               source );
        if( choice < 0 ) {
            return false;
        }
        choices.radio = choice;
        return valid_item_activation_choices( source, method, choices, calendar::now( wr ) );
    }
    const item *used = ccb::domains::items::get_usable_item( source,  method );
    const use_function *use = used ? used->type->get_use( method ) : nullptr;
    if( method == "salvage" ) {
        const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
        return actor && wr != nullptr && wr->primary_avatar() != nullptr &&
               actor->query_salvage_choices( wr->u(), source, choices );
    }
    return use && use->get_actor_ptr() &&
           use->get_actor_ptr()->query_activation_choices( wr, choices );
}

bool valid_item_activation_choices( const item &source, const std::string &method,
                                    const item_activation_choices &choices,
                                    const time_point &now )
{
    if( choices.cable_link && method != "link_up" ) {
        return false;
    }
    if( method.empty() ) {
        return choices.empty() && supports_owned_item_activation( source, method );
    }
    const item *used = ccb::domains::items::get_usable_item( source,  method );
    const use_function *use = used ? used->type->get_use( method ) : nullptr;
    return use && use->get_actor_ptr() &&
           use->get_actor_ptr()->valid_activation_choices( choices, now );
}

namespace
{
bool validate_owned_activation_target( Character &who, map &here, ccb::sim::WorldRuntime *wr,
                                       const item_location &source, const std::string &method,
                                       const tripoint_abs_ms &target, bool allow_theft,
                                       bool allow_wet, const item_activation_choices &choices,
                                       bool examine_pry )
{
    if( who.mind().activity || who.get_moves() <= 0 || !source ||
        resolve_item_source( who, here, capture_item_source( who, source ) ) != source ||
        ( examine_pry ? ccb::domains::items::get_quality( *source, quality_id( "PRY" ) ) < 1 :
          !valid_item_activation_choices( *source, method, choices, calendar::now( who.world() ) ) ) ||
        source->is_broken() ||
        who.has_effect( efftype_id( "incorporeal" ) ) || !ccb::domains::maps::inbounds( here, target ) ||
        rl_dist( who.pos_abs(), target ) > 1 ||
        ( !source->is_owned_by( who, true ) && !allow_theft ) ) {
        return false;
    }
    const adjacent_tool_action action = adjacent_tool_method( method );
    if( action != adjacent_tool_action::none ) {
        const item *tool = examine_pry ? source.get_item() :
                           ccb::domains::items::get_usable_item( *source, method );
        if( !tool || !valid_adjacent_tool_target( action, who, here, *tool, target ) ) {
            return false;
        }
    }
    if( action == adjacent_tool_action::tree && !allow_theft &&
        !ccb::domains::game::local_faction_action_warning( *wr, who ).empty() ) {
        return false;
    }
    if( source->wetness && source->has_flag( flag_WATER_BREAK_ACTIVE ) && !allow_wet ) {
        return false;
    }
    // Opening a spilling pocket requires a separate owner destination choice.
    // Never let an NPC proxy silently choose where the player's liquids go.
    for( item_location parent = source; parent.has_parent(); ) {
        const item_pocket *pocket = parent.parent_pocket();
        parent = parent.parent_item();
        if( pocket && pocket->will_spill_if_unsealed() && !pocket->empty() &&
            parent.where() != item_location::type::map && !who.is_wielding( *parent ) ) {
            return false;
        }
    }
    if( examine_pry || method.empty() ) {
        return true;
    }
    const tripoint_bub_ms position = ccb::domains::maps::get_bub( here, target );
    const item *used = ccb::domains::items::get_usable_item( *source, method );
    const use_function *use = used ? used->type->get_use( method ) : nullptr;
    if( !use || !ccb::domains::items::ammo_sufficient( *used, &who, method ) ||
        !use->can_call( who, *used, &here, position ).success() ) {
        return false;
    }
    if( choices.cable_link ) {
        const iuse_actor *link = use->get_actor_ptr();
        if( !link || used != source.get_item() ||
            !link->valid_cable_link_choice( who, here, *used, *choices.cable_link ) ) {
            return false;
        }
    }
    return true;
}
} // namespace

static bool activate_owned_item( Character &who, item_location source,
                                 const std::string &method, const tripoint_abs_ms &target,
                                 bool allow_theft, bool allow_wet,
                                 const item_activation_choices &choices, bool examine_pry )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const character_action_guard lifetime( who );
    if( !lifetime || !validate_owned_activation_target(
            who, here, wr, source, method, target, allow_theft, allow_wet, choices, examine_pry ) ) {
        return false;
    }
    const adjacent_tool_action action = adjacent_tool_method( method );
    const bool wet = source->wetness && source->has_flag( flag_WATER_BREAK_ACTIVE );
    const tripoint_bub_ms position = ccb::domains::maps::get_bub( here, target );

    const activity_execution previous_execution = who.mind().activity.execution();
    who.mind().activity.set_execution( activity_execution::authoritative );
    const on_out_of_scope continue_authority( [&]() {
        if( lifetime ) {
            who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative :
                                        previous_execution );
        }
    } );
    source.overflow( here );
    if( !lifetime || !source ) {
        return false;
    }
    ccb::domains::items::handle_pickup_ownership( *(source),  who );
    if( !lifetime || !source ) {
        return false;
    }
    if( wet ) {
        source->deactivate();
        ccb::domains::items::set_random_fault_of_type( *(source),  "wet", true );
        if( source->has_flag( flag_ELECTRONIC ) ) {
            ccb::domains::items::set_random_fault_of_type( *(source),  "shorted", true );
        }
    }
    const bool in_place = source->has_flag( flag_ALLOWS_REMOTE_USE ) || who.is_worn( *source );
    int pre_obtain_moves = who.get_moves();
    if( !in_place ) {
        const bool carried = source.held_by( who );
        source = source.obtain( who, 1 );
        if( !lifetime || !source ) {
            return false;
        }
        if( !carried ) {
            pre_obtain_moves = who.get_moves();
        }
    }
    if( action == adjacent_tool_action::tree &&
        !ccb::domains::game::warn_character_maybe_anger_local_faction(
            *wr, who, true, false, allow_theft ) ) {
        return false;
    }
    const bool map_light = in_place && source.where() == item_location::type::map;
    if( map_light ) {
        ccb::domains::maps::update_lum( here,  source, false );
    }
    who.inventory_state().last_item = source->typeId();
    if( examine_pry ) {
        iuse::crowbar( &who, source.get_item(), position );
    } else if( method.empty() ) {
        who.Character::invoke_item( source.get_item(), position, pre_obtain_moves );
    } else {
        who.invoke_item( source.get_item(), method, position, pre_obtain_moves, &choices );
    }
    if( !lifetime ) {
        return true;
    }
    if( source ) {
        if( map_light ) {
            ccb::domains::maps::update_lum( here,  source, true );
        }
        if( in_place ) {
            source.make_active();
        }
        source.on_contents_changed();
    }
    who.body_state().recoil = MAX_RECOIL;
    return true;
}

bool execute_owned_item_activation( Character &who, item_location source,
                                    const std::string &method, const tripoint_abs_ms &target,
                                    bool allow_theft, bool allow_wet,
                                    const item_activation_choices &choices )
{
    return activate_owned_item( who, source, method, target, allow_theft, allow_wet, choices, false );
}

bool execute_owned_prying( Character &who, item_location tool, const tripoint_abs_ms &target,
                           bool allow_theft, bool allow_wet )
{
    return activate_owned_item( who, tool, "CROWBAR", target, allow_theft, allow_wet, {}, true );
}
