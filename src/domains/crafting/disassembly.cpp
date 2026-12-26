#include "domains/crafting/disassembly.h"

#include <set>
#include <string>
#include <utility>

#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/activity_helpers.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/crafting.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_query_ops.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"

namespace
{
const itype_id itype_disassembly( "disassembly" );

const recipe &uncraft_recipe( const item &value )
{
    return value.typeId() == itype_disassembly ? ccb::domains::items::get_making( value ) :
           recipe_dictionary::get_uncraft( value.typeId() );
}

item preview_disassembly( const item &target, int quantity )
{
    if( target.typeId() == itype_disassembly ) {
        return item( target );
    }
    item original( target );
    return item( &uncraft_recipe( target ), quantity, original );
}
}

void disassembly_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "source", source );
    out.member( "type", type );
    out.member( "recipe", recipe );
    out.member( "quantity", quantity );
    out.member( "allow_favorite", allow_favorite );
    out.member( "allow_worn", allow_worn );
    out.member( "allow_theft", allow_theft );
    out.end_object();
}

void disassembly_selection::deserialize( const JsonObject &data )
{
    data.read( "source", source, true );
    data.read( "type", type, true );
    data.read( "recipe", recipe, true );
    data.read( "quantity", quantity, true );
    data.read( "allow_favorite", allow_favorite );
    data.read( "allow_worn", allow_worn );
    data.read( "allow_theft", allow_theft );
}

void disassembly_preparation::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "source", source );
    out.member( "placement", static_cast<int>( placement ) );
    out.member( "weapon", weapon );
    out.member( "tools", tools );
    if( disposition ) {
        out.member( "disposition" );
        out.start_object();
        out.member( "action", disposition->action );
        out.member( "container", disposition->container );
        out.member( "pocket", disposition->pocket );
        out.end_object();
    }
    out.end_object();
}

void disassembly_preparation::deserialize( const JsonObject &data )
{
    data.read( "source", source, true );
    placement = static_cast<craft_placement>( data.get_int( "placement" ) );
    data.read( "weapon", weapon, true );
    data.read( "tools", tools, true );
    disposition.reset();
    if( data.has_object( "disposition" ) ) {
        const JsonObject choice = data.get_object( "disposition" );
        disposition = item_disposition{ choice.get_string( "action" ),
                                        choice.get_int64( "container" ), choice.get_int64( "pocket" ) };
    }
}

bool accessible_disassembly( Character &who, const item_location &target )
{
    if( !target || activity_helpers::activity_item_reserved_for_other( *target, who ) ||
        ( target.carrier() && !target.held_by( who ) ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    return resolve_item_source( who, here, capture_item_source( who, target ) ) == target &&
           ( target.held_by( who ) ||
             ccb::domains::maps::clear_path( here, who.pos_bub(), target.pos_bub( here ), 1, 1, 100 ) );
}

disassembly_selection capture_disassembly( Character &who, const item_location &target,
        int quantity )
{
    disassembly_selection selected;
    selected.source = capture_item_source( who, target );
    selected.type = target->typeId();
    selected.recipe = uncraft_recipe( *target ).ident();
    selected.quantity = target->typeId() == itype_disassembly ?
                        ccb::domains::items::get_making_batch_size( *( target ) ) :
                        quantity;
    return selected;
}

item_location resolve_disassembly( Character &who, const disassembly_selection &selected )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    item_location target = resolve_item_source( who, here, selected.source );
    if( !accessible_disassembly( who, target ) || target->typeId() != selected.type ||
        !ccb::domains::items::is_disassemblable( *( target ) ) ||
        uncraft_recipe( *target ).ident() != selected.recipe ||
        selected.quantity <= 0 ||
        ( target->typeId() == itype_disassembly ? selected.quantity !=
          ccb::domains::items::get_making_batch_size( *( target ) ) :
          selected.quantity > ( target->count_by_charges() ? target->charges : 1 ) ) ||
        ( target->is_favorite && !selected.allow_favorite ) ||
        ( who.is_worn( *target ) && !selected.allow_worn ) ||
        ( !target->is_owned_by( who, true ) && !selected.allow_theft ) ) {
        return item_location::nowhere;
    }
    return target;
}

std::optional<disassembly_selection> query_disassembly_selection( Character &who,
        item_location target, bool interactive, bool all_charges )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    if( !accessible_disassembly( who, target ) ) {
        return std::nullopt;
    }
    const auto can = ccb::domains::character::can_disassemble( who,  *target,
                     who.crafting_inventory() );
    if( !can.success() ) {
        who.add_msg_if_player( m_info, "%s", can.c_str() );
        return std::nullopt;
    }
    disassembly_selection selected = capture_disassembly( who, target,
                                     target->count_by_charges() ? target->charges : 1 );
    ccb::sim::WorldRuntime *const wr = who.world();
    const bool player = wr != nullptr && wr->primary_character() != nullptr && &who == &wr->player();
    if( target->is_favorite ) {
        if( !player ) {
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const fav_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::confirm(
                        "disassembly::favorite",
                        _( "You're going to disassemble favorited item.\nAre you sure?" ) ) );
        if( !fav_ans || fav_ans->cancelled || !fav_ans->confirmed ) {
            return std::nullopt;
        }
    }
    if( who.is_worn( *target ) ) {
        if( !player ) {
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const worn_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::confirm(
                        "disassembly::worn",
                        _( "You're going to disassemble worn item.\nAre you sure?" ) ) );
        if( !worn_ans || worn_ans->cancelled || !worn_ans->confirmed ) {
            return std::nullopt;
        }
    }
    if( !target->is_owned_by( who, true ) ) {
        if( !player ) {
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const theft_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::confirm(
                        "disassembly::theft",
                        string_format( _( "Disassembling the %s may anger the people who own it, continue?" ),
                                       target->tname() ) ) );
        if( !theft_ans || theft_ans->cancelled || !theft_ans->confirmed ) {
            return std::nullopt;
        }
    }
    selected.allow_favorite = target->is_favorite;
    selected.allow_worn = who.is_worn( *target );
    selected.allow_theft = !target->is_owned_by( who, true );
    const recipe &rec = uncraft_recipe( *target );
    if( player && interactive &&
        options_manager::get_option<bool>( wr != nullptr ? wr->options() : nullptr,
                                           "QUERY_DISASSEMBLE" ) &&
        target->typeId() != itype_disassembly ) {
        std::string list;
        for( const item_comp &component : ccb::domains::items::get_uncraft_components( *( target ) ) ) {
            list += "- " + component.to_string() + "\n";
        }
        if( !rec.learn_by_disassembly.empty() && !who.knows_recipe( &rec ) &&
            ccb::domains::character::can_decomp_learn( who,  rec ) ) {
            list += _( "You feel you may be able to understand this object's construction.\n" );
        }
        const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::confirm(
                        "disassembly::confirm",
                        string_format( _( "Disassembling the %s may yield:\n%s\nReally disassemble?" ),
                                       target->tname(), list ) ) );
        if( !confirm_ans || confirm_ans->cancelled || !confirm_ans->confirmed ) {
            return std::nullopt;
        }
    }
    if( player && target->typeId() != itype_disassembly && target->count_by_charges() &&
        !all_charges && target->charges > 1 ) {
        const ccb::protocol::ChoiceAnswer *const qty_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::integer_input(
                        "disassembly::quantity",
                        string_format( _( "Disassemble how many %s [MAX: %d]: " ),
                                       target->type_name( 1 ), target->charges ),
                        true, target->charges ) );
        if( !qty_ans || qty_ans->cancelled || !qty_ans->int_value ||
            *qty_ans->int_value <= 0 || *qty_ans->int_value > target->charges ) {
            return std::nullopt;
        }
        selected.quantity = *qty_ans->int_value;
    }
    return resolve_disassembly( who, selected ) ? std::make_optional( selected ) : std::nullopt;
}

std::optional<disassembly_preparation> query_disassembly_preparation( Character &who,
        const disassembly_selection &selected )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const item_location target = resolve_disassembly( who, selected );
    if( !target ) {
        return std::nullopt;
    }
    disassembly_preparation choice;
    choice.source = target->uid().get_value();
    const item preview = preview_disassembly( *target, selected.quantity );
    ccb::sim::WorldRuntime *const wr = who.world();
    const bool player = wr != nullptr && wr->primary_character() != nullptr && &who == &wr->player();
    if( target == who.get_wielded_item() &&
        can_place_selected_craft( who, preview, std::nullopt, false, craft_placement::wield ) ) {
        choice.placement = craft_placement::wield;
    } else if( player ) {
        const auto placement = query_craft_placement( who, preview, std::nullopt, false );
        if( !placement ) {
            return std::nullopt;
        }
        choice.placement = *placement;
    } else if( !can_place_selected_craft( who, preview, std::nullopt, false, choice.placement ) ) {
        choice.placement = craft_placement::work_on_ground;
    }
    if( choice.placement == craft_placement::wield && who.has_wield_conflicts( preview ) &&
        target != who.get_wielded_item() ) {
        choice.weapon = capture_item_source( who, who.get_wielded_item() );
        choice.disposition = query_item_disposition( who, who.get_wielded_item() );
        if( !choice.disposition ) {
            return std::nullopt;
        }
    }
    temp_crafting_inventory nearby;
    nearby.form_from_map( who.pos_bub(), pickup_range, &who );
    const requirement_data requirements = uncraft_recipe( *target ).disassembly_requirements();
    for( const auto &group : requirements.get_tools() ) {
        choice.tools.push_back( ccb::domains::character::select_tool_component( who,  group, 1, nearby,
                                true, true,
                                player ) );
    }
    return validate_disassembly_preparation( who, selected, choice ) ?
           std::make_optional( choice ) : std::nullopt;
}

bool validate_disassembly_preparation( Character &who, const disassembly_selection &selected,
                                       disassembly_preparation &preparation )
{
    const item_location target = resolve_disassembly( who, selected );
    if( !target || target->uid().get_value() != preparation.source ||
        preparation.placement < craft_placement::automatic ||
        preparation.placement > craft_placement::drop ||
        !ccb::domains::character::can_disassemble( who,  *target, who.crafting_inventory() ).success() ) {
        return false;
    }
    const item preview = preview_disassembly( *target, selected.quantity );
    if( !can_place_selected_craft( who, preview, std::nullopt, false, preparation.placement ) ) {
        return false;
    }
    const bool puts_weapon_away = preparation.placement == craft_placement::wield &&
                                  who.has_wield_conflicts( preview ) && target != who.get_wielded_item();
    if( puts_weapon_away ) {
        ccb::sim::WorldRuntime *const wr = who.world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &here = wr->current_map();
        const item_location weapon = resolve_item_source( who, here, preparation.weapon );
        if( !weapon || weapon != who.get_wielded_item() || !preparation.disposition ||
            !valid_item_disposition( who, weapon, *preparation.disposition ) ) {
            return false;
        }
    } else if( preparation.disposition ) {
        return false;
    }
    const requirement_data &native = uncraft_recipe( *target ).disassembly_requirements();
    const requirement_data tools_only( native.get_tools(), native.get_qualities(), {} );
    std::vector<comp_selection<item_comp>> no_materials;
    return validate_requirement_selection( who, tools_only, no_materials, preparation.tools );
}

bool start_owned_disassembly( Character &who, const std::vector<disassembly_selection> &selected,
                              bool recursive )
{
    const ccb::sim::WorldRuntime *const wr = who.world();
    const bool client_mode = wr != nullptr && wr->mp_hooks() != nullptr &&
                             wr->mp_hooks()->is_client_mode( *wr );
    if( client_mode || who.mind().activity || who.is_dead_state() || who.get_moves() <= 0 ||
        !ccb::domains::character::has_morale_to_craft( who ) || selected.empty() ) {
        return false;
    }
    std::set<int64_t> originals;
    for( const disassembly_selection &selection : selected ) {
        const item_location target = resolve_disassembly( who, selection );
        if( !target || !originals.insert( target->uid().get_value() ).second ||
            !ccb::domains::character::can_disassemble( who,  *target, who.crafting_inventory() ).success() ) {
            return false;
        }
    }
    who.assign_activity( disassemble_activity_actor( selected, recursive ) );
    return true;
}
