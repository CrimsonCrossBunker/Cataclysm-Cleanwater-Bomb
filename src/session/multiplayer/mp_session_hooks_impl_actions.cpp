#include "session/multiplayer/mp_session_hooks_impl.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/item_repair.h"
#include "domains/map/map_viewpoint.h"
#include "domains/character/martial_style_selection.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_melee.h"
#include "session/multiplayer/mp_peek.h"
#include "session/multiplayer/mp_throw.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_control.h"

namespace ccb::session::mp
{
bool MpSessionHooksImpl::client_creature_throw( sim::WorldRuntime &rt,
        const grab_selection &choice ) const
{
    return cata_mp::client_grab( rt, choice );
}

namespace
{

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms{ c.x, c.y, c.z };
}

tripoint_bub_ms to_bub( const protocol::world_coord &c ) noexcept
{
    return tripoint_bub_ms{ c.x, c.y, c.z };
}

} // namespace

bool MpSessionHooksImpl::client_name_monster(
    sim::WorldRuntime &rt, const monster &subject,
    const protocol::world_coord &origin_abs, const std::string &name,
    const map_viewpoint *const observation ) const
{
    std::optional<map_viewpoint> obs;
    if( observation != nullptr ) {
        obs = *observation;
    }
    return cata_mp::client_name_monster( rt, subject, to_abs( origin_abs ), name, obs );
}

void MpSessionHooksImpl::client_request_melee(
    sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
    const protocol::MeleeActionKind action ) const
{
    cata_mp::melee_action act = cata_mp::melee_action::strike;
    if( action == protocol::MeleeActionKind::reach ) {
        act = cata_mp::melee_action::reach;
    } else if( action == protocol::MeleeActionKind::technique ) {
        act = cata_mp::melee_action::technique;
    }
    cata_mp::client_request_melee( rt, to_bub( target_bub ), act );
}

bool MpSessionHooksImpl::client_auto_mine(
    sim::WorldRuntime &rt, const protocol::world_coord &target_abs ) const
{
    return cata_mp::client_auto_mine( rt, to_abs( target_abs ) );
}

bool MpSessionHooksImpl::client_query_ledge_move(
    sim::WorldRuntime &rt, const protocol::world_coord &ledge_abs ) const
{
    return cata_mp::client_query_ledge_move( rt, to_abs( ledge_abs ) );
}

bool MpSessionHooksImpl::client_query_vertical_move(
    sim::WorldRuntime &rt, const int direction,
    const std::optional<protocol::world_coord> &ledge_abs ) const
{
    std::optional<tripoint_abs_ms> ledge;
    if( ledge_abs ) {
        ledge = to_abs( *ledge_abs );
    }
    return cata_mp::client_query_vertical_move( rt, direction, ledge );
}

bool MpSessionHooksImpl::client_query_peek(
    sim::WorldRuntime &rt, const int direction ) const
{
    return cata_mp::client_query_peek( rt, direction );
}

bool MpSessionHooksImpl::client_peek(
    sim::WorldRuntime &rt, const protocol::world_coord &origin_abs,
    const protocol::world_coord &target_abs ) const
{
    return cata_mp::client_peek( rt, to_abs( origin_abs ), to_abs( target_abs ) );
}

std::optional<bool> MpSessionHooksImpl::client_activate_bionic(
    sim::WorldRuntime &rt, const bionic &bio,
    const bionic_activation_choices *const choices ) const
{
    return cata_mp::client_activate_bionic( rt, bio, choices );
}

std::optional<bool> MpSessionHooksImpl::client_deactivate_bionic(
    sim::WorldRuntime &rt, const bionic &bio ) const
{
    return cata_mp::client_deactivate_bionic( rt, bio );
}

std::optional<bool> MpSessionHooksImpl::client_cast_spell(
    sim::WorldRuntime &rt, const std::string &spell_id_str,
    const std::optional<protocol::world_coord> &target_abs ) const
{
    std::optional<tripoint_abs_ms> abs_target;
    if( target_abs ) {
        abs_target = to_abs( *target_abs );
    }
    return cata_mp::client_cast_spell( rt, spell_id( spell_id_str ), abs_target );
}

bool MpSessionHooksImpl::client_start_read(
    sim::WorldRuntime &rt, const item_location &book,
    const item_location &ereader, const bool continuous,
    const int learner_id ) const
{
    return cata_mp::client_start_read( rt, book, ereader, continuous, learner_id );
}

void MpSessionHooksImpl::client_start_reload(
    sim::WorldRuntime &rt, const item_location &selected,
    const item_location &target, const item_location &ammo,
    const int quantity, const int pocket, const bool allow_theft,
    const bool allow_hammer ) const
{
    cata_mp::client_start_reload(
        rt, selected, target, ammo, quantity, pocket, allow_theft, allow_hammer );
}

bool MpSessionHooksImpl::client_activate_item(
    sim::WorldRuntime &rt, const item_location &source, std::string &method,
    const std::optional<protocol::world_coord> &target_abs,
    const item_activation_choices *const choices ) const
{
    std::optional<tripoint_abs_ms> tgt;
    if( target_abs ) {
        tgt = to_abs( *target_abs );
    }
    return cata_mp::client_activate_item( rt, source, method, tgt, choices );
}

void MpSessionHooksImpl::client_resume_craft(
    sim::WorldRuntime &rt, const item_location &source ) const
{
    cata_mp::client_resume_craft( rt, source );
}

bool MpSessionHooksImpl::client_start_butchery(
    sim::WorldRuntime &rt, const std::vector<butchery_selection> &selected ) const
{
    return cata_mp::client_start_butchery( rt, selected );
}

bool MpSessionHooksImpl::client_start_disassembly(
    sim::WorldRuntime &rt, const std::vector<disassembly_selection> &selected,
    const bool recursive ) const
{
    return cata_mp::client_start_disassembly( rt, selected, recursive );
}

void MpSessionHooksImpl::client_start_construction(
    sim::WorldRuntime &rt, const construction_selection &selected ) const
{
    cata_mp::client_start_construction( rt, selected );
}

bool MpSessionHooksImpl::client_start_blueprint_construction(
    sim::WorldRuntime &rt, const std::string &construction_id_str,
    const protocol::world_coord &position_abs ) const
{
    return cata_mp::client_start_blueprint_construction(
               rt, construction_str_id( construction_id_str ), to_abs( position_abs ) );
}

bool MpSessionHooksImpl::client_change_construction(
    sim::WorldRuntime &rt, const protocol::world_coord &position_abs,
    const std::int64_t uid, const bool remove ) const
{
    return cata_mp::client_change_construction( rt, to_abs( position_abs ), uid, remove );
}

bool MpSessionHooksImpl::client_examine_pry(
    sim::WorldRuntime &rt, const item_location &tool,
    const protocol::world_coord &target_abs ) const
{
    return cata_mp::client_examine_pry( rt, tool, to_abs( target_abs ) );
}

bool MpSessionHooksImpl::client_take_down_furniture(
    sim::WorldRuntime &rt, const deployed_furniture_selection &choice ) const
{
    return cata_mp::client_take_down_furniture( rt, choice );
}

bool MpSessionHooksImpl::client_terrain_examine(
    sim::WorldRuntime &rt, const terrain_examine_selection &choice ) const
{
    return cata_mp::client_terrain_examine( rt, choice );
}

bool MpSessionHooksImpl::client_safe_interaction(
    sim::WorldRuntime &rt, const safe_interaction &choice ) const
{
    return cata_mp::client_safe_interaction( rt, choice );
}

bool MpSessionHooksImpl::client_fireplace_selection(
    sim::WorldRuntime &rt, const fireplace_selection &choice ) const
{
    return cata_mp::client_fireplace_selection( rt, choice );
}

bool MpSessionHooksImpl::client_finish_arc_furnace(
    sim::WorldRuntime &rt, const arc_furnace::completion &choice ) const
{
    return cata_mp::client_finish_arc_furnace( rt, choice );
}

bool MpSessionHooksImpl::client_stook_command(
    sim::WorldRuntime &rt, const stook::command &choice ) const
{
    return cata_mp::client_stook_command( rt, choice );
}

bool MpSessionHooksImpl::client_autoclave_command(
    sim::WorldRuntime &rt, const autoclave::command &choice ) const
{
    return cata_mp::client_autoclave_command( rt, choice );
}

bool MpSessionHooksImpl::client_mill_command(
    sim::WorldRuntime &rt, const mill::command &choice ) const
{
    return cata_mp::client_mill_command( rt, choice );
}

bool MpSessionHooksImpl::client_farming_command(
    sim::WorldRuntime &rt, const farming_command &command ) const
{
    return cata_mp::client_farming_command( rt, command );
}

bool MpSessionHooksImpl::client_kiln_command(
    sim::WorldRuntime &rt, const charcoal_kiln::command &command ) const
{
    return cata_mp::client_kiln_command( rt, command );
}

bool MpSessionHooksImpl::client_smoking_rack_command(
    sim::WorldRuntime &rt, const smoking_rack::command &command ) const
{
    return cata_mp::client_smoking_rack_command( rt, command );
}

bool MpSessionHooksImpl::client_fermentation_command(
    sim::WorldRuntime &rt, const fermentation_vessel::command &command ) const
{
    return cata_mp::client_fermentation_command( rt, command );
}

bool MpSessionHooksImpl::client_keg_command(
    sim::WorldRuntime &rt, const keg::command &command ) const
{
    return cata_mp::client_keg_command( rt, command );
}

bool MpSessionHooksImpl::client_furniture_reload(
    sim::WorldRuntime &rt, const furniture_reload::command &command ) const
{
    return cata_mp::client_furniture_reload( rt, command );
}

bool MpSessionHooksImpl::client_siphon_vehicle(
    Character &who, map &here, vehicle &target, const vehicle_part &part ) const
{
    return cata_mp::client_siphon_vehicle( who, here, target, part );
}

bool MpSessionHooksImpl::can_prepare_throw(
    Character &who, const item_location &source ) const
{
    return cata_mp::can_prepare_throw( who, source );
}

bool MpSessionHooksImpl::throw_keeps_wielded(
    Character &who, const item_location &source ) const
{
    return cata_mp::throw_keeps_wielded( who, source );
}

protocol::ThrowCmd MpSessionHooksImpl::make_throw_cmd(
    const Character &who, const item_location &source ) const
{
    return to_throw_cmd( cata_mp::make_throw_intent( who, source ) );
}

std::optional<sim::session::PeekAuthorizationView> MpSessionHooksImpl::client_peek_authorization(
    const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return std::nullopt;
    }
    const std::optional<cata_mp::peek_authorization> peek =
        cata_mp::client_peek_authorization( rt );
    if( !peek ) {
        return std::nullopt;
    }
    sim::session::PeekAuthorizationView view;
    view.request = peek->request;
    view.origin = to_wc( peek->origin );
    view.target = to_wc( peek->target );
    view.viewpoint = to_wc( peek->viewpoint );
    view.z_range = peek->z_range;
    view.over_ledge = peek->over_ledge;
    view.direction = peek->direction;
    view.standing = peek->standing;
    return view;
}

void MpSessionHooksImpl::client_request_throw(
    sim::WorldRuntime &rt, const protocol::ThrowCmd &cmd ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_request_throw( rt, from_throw_cmd( cmd ) );
    }
}

bool MpSessionHooksImpl::owns_inventory_activity( const Character &who ) const
{
    return cata_mp::owns_inventory_activity( who );
}

bool MpSessionHooksImpl::inventory_activity_view( const player_activity &activity ) const
{
    return cata_mp::inventory_activity_view( activity );
}

void MpSessionHooksImpl::client_request_pickup(
    sim::WorldRuntime &rt, const Pickup::selection &selection ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_request_pickup( rt, selection );
    }
}

bool MpSessionHooksImpl::client_appliance_conversion(
    sim::WorldRuntime &rt, const appliance_conversion_selection &choice ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::client_appliance_conversion( rt, choice );
}

bool MpSessionHooksImpl::client_select_martial_style(
    sim::WorldRuntime &rt, const martial_style_choice &choice ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::client_select_martial_style( rt, choice );
}

void MpSessionHooksImpl::client_start_consume(
    sim::WorldRuntime &rt, const item_location &source,
    const bool allow_consequences, const bool allow_theft,
    const bool reprompt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_consume( rt, source, allow_consequences, allow_theft, reprompt );
    }
}

void MpSessionHooksImpl::client_start_consume_ground(
    sim::WorldRuntime &rt, const ground_food_target &target,
    const bool allow_consequences ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_consume_ground( rt, target, allow_consequences );
    }
}

void MpSessionHooksImpl::client_start_craft(
    sim::WorldRuntime &rt, const craft_command &command ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_craft( rt, command );
    }
}

void MpSessionHooksImpl::client_start_firstaid(
    sim::WorldRuntime &rt, const item_location &source, Character &patient,
    const std::string &bodypart_id_str, const bool allow_theft,
    const bool reprompt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_firstaid(
            rt, source, patient, bodypart_str_id( bodypart_id_str ), allow_theft, reprompt );
    }
}

void MpSessionHooksImpl::client_start_insert(
    sim::WorldRuntime &rt, const insert_selection &selection ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_insert( rt, selection );
    }
}

void MpSessionHooksImpl::client_start_item_move(
    sim::WorldRuntime &rt, const item_move_selection &selection ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_item_move( rt, selection );
    }
}

void MpSessionHooksImpl::client_start_mending(
    sim::WorldRuntime &rt, const item_location &target,
    const item_repair::mending_selection &selection ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_start_mending( rt, target, selection );
    }
}

bool MpSessionHooksImpl::client_start_selected_repair(
    sim::WorldRuntime &rt, const item_location &tool, const std::string &method,
    const item_repair::repair_target &target ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::client_start_selected_repair( rt, tool, method, target );
}

bool MpSessionHooksImpl::client_vehicle_control(
    sim::WorldRuntime &rt, const vehicle_control_selection &choice ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::client_vehicle_control( rt, choice );
}

bool MpSessionHooksImpl::client_manage_vehicle(
    Character &who, map &here, vehicle &target,
    const vehicle_management_selection &choice, const vehicle_part *const part ) const
{
    return cata_mp::client_manage_vehicle( who, here, target, choice, part );
}

} // namespace ccb::session::mp
