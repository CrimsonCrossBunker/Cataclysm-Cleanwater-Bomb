#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/creatures/creature.h"
#include "domains/items/flag.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_source.h"
#include "domains/systems/magic.h"
#include "domains/character/martialarts.h"
#include "domains/character/martial_style_selection.h"
#include "session/multiplayer/mp_item_source.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/systems/spell_casting_choice.h"
#include "domains/systems/cata_scope_helpers.h"
#include "sim/session/session_domain_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_JACKHAMMER( "ACT_JACKHAMMER" );
static const activity_id ACT_PICKAXE( "ACT_PICKAXE" );
static const bionic_id bio_flashbang( "bio_flashbang" );
static const bionic_id bio_magnet( "bio_magnet" );
static const bionic_id bio_remote( "bio_remote" );
static const bionic_id bio_resonator( "bio_resonator" );
static const bionic_id bio_shockwave( "bio_shockwave" );
static const bionic_id bio_teleport( "bio_teleport" );
static const bionic_id bio_water_extractor( "bio_water_extractor" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void refresh_vehicles_at_changed_tiles( const map &here,
                                        inventory_activity_host_state &state )
{
    std::sort( state.changed_tiles.begin(), state.changed_tiles.end() );
    state.changed_tiles.erase( std::unique( state.changed_tiles.begin(), state.changed_tiles.end() ),
                               state.changed_tiles.end() );
    for( const tripoint_abs_ms &position : state.changed_tiles ) {
        const tripoint_bub_ms tile = here.get_bub( position );
        if( !here.has_loaded_submap( tile ) ) {
            continue;
        }
        if( const auto target = here.veh_at( tile ) ) {
            state.refresh_vehicle_snapshots.push_back( target->vehicle().uid().get_value() );
        }
    }
}

bool start_bionic_action( Character &who, const JsonObject &request, bool activate,
                          bool &refresh_observers )
{
    const int64_t uid = request.get_int64( "bionic_uid" );
    if( uid <= 0 || uid > std::numeric_limits<unsigned int>::max() ) {
        return false;
    }
    bionic_activation_choices choices;
    request.read( "martial_style", choices.martial_style );
    request.read( "water_corpse", choices.water_corpse );
    request.read( "weapon", choices.weapon );
    request.read( "radio", choices.radio );
    if( request.has_member( "remote_vehicle_action" ) || request.has_member( "remote_vehicle_uid" ) ) {
        item_activation_choices remote;
        request.read( "remote_vehicle_action", remote.remote_vehicle_action );
        request.read( "remote_vehicle_uid", remote.remote_vehicle_uid );
        choices.remote_vehicle = std::move( remote );
    }
    if( request.has_object( "unwield" ) ) {
        const JsonObject choice = request.get_object( "unwield" );
        choices.unwield = item_disposition{ choice.get_string( "action" ),
                                            choice.get_int64( "container" ), choice.get_int64( "pocket" ) };
    }
    tripoint_abs_ms target;
    if( request.read( "target", target ) ) {
        choices.target = target;
    }
    const bionic_id type( request.get_string( "bionic_type" ) );
    // A world callback may retire the activator after affecting bystanders.
    // Refresh conservatively even if native activation subsequently returns false.
    refresh_observers = activate &&
                        ( type == bio_flashbang || type == bio_shockwave ||
                          type == bio_resonator || type == bio_magnet ||
                          type == bio_water_extractor || type == bio_teleport ||
                          type == bio_remote );
    return execute_owned_bionic_action( who, static_cast<unsigned int>( uid ), type, choices,
                                        activate ? bionic_action::activate : bionic_action::deactivate );
}

bool start_spell( Character &who, const JsonObject &request )
{
    const character_action_guard lifetime( who );
    const spell_id id( request.get_string( "spell" ) );
    if( !lifetime || who.mind().activity || who.get_moves() <= 0 || !id.is_valid() ||
        !who.progression().magic->knows_spell( id ) || who.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }
    std::optional<tripoint_abs_ms> target;
    request.read( "target", target );
    spell selected = who.progression().magic->get_spell( id );
    if( target ) {
        spell_casting_choice choice;
        choice.target = target;
        if( !spell_needs_target_choice( selected, who ) ||
            !valid_spell_casting_choice( who, selected, choice, true, false ) ) {
            return false;
        }
    }
    const activity_execution previous = who.mind().activity.execution();
    who.mind().activity.set_execution( activity_execution::authoritative );
    const on_out_of_scope restore_execution( [&]() {
        if( lifetime ) {
            who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative : previous );
        }
    } );
    const map *here = ( target && who.world() != nullptr &&
                        who.world()->active_map_context() != nullptr ) ?
                      &who.world()->current_map() : nullptr;
    const bool started = who.cast_spell( selected, false,
                                         here != nullptr ? std::make_optional( here->get_bub( *target ) ) : std::nullopt );
    if( lifetime && started ) {
        who.progression().magic->last_spell = id;
    }
    return started;
}

void refresh_repaired_item( inventory_activity_host_state &state, const item_source &target )
{
    state.refresh_observers = true;
    if( target.kind != "carried" ) {
        state.changed_tiles.push_back( target.position );
    }
    if( target.kind == "vehicle_part" || target.kind == "vehicle" ) {
        state.refresh_vehicle_snapshots.push_back( target.vehicle );
    }
}

bool start_item_use( Character &who, map &here, const JsonObject &request,
                     inventory_activity_host_state &state, const std::string &kind )
{
    item_source identity;
    request.read( "source", identity, true );
    item_location source = resolve_item_source( who, here, identity );
    if( !source || source->typeId().str() != request.get_string( "item_type" ) ) {
        return false;
    }
    tripoint_abs_ms target;
    request.read( "target", target, true );
    item_activation_choices choices;
    if( request.has_member( "timer_seconds" ) ) {
        choices.timer_seconds = request.get_int( "timer_seconds" );
    }
    request.read( "radio", choices.radio );
    request.read( "remote_vehicle_action", choices.remote_vehicle_action );
    request.read( "remote_vehicle_uid", choices.remote_vehicle_uid );
    request.read( "fire_target", choices.fire_target );
    request.read( "fire_tinder", choices.fire_tinder );
    request.read( "lumber", choices.lumber );
    request.read( "salvage", choices.salvage );
    request.read( "salvage_batch", choices.salvage_batch );
    request.read( "cable_link", choices.cable_link );
    if( kind == "examine_pry" ) {
        return execute_owned_prying( who, source, target,
                                     request.get_bool( "allow_theft", false ),
                                     request.get_bool( "allow_wet", false ) );
    }
    const bool automatic = kind == "auto_mine";
    const std::string method = request.get_string( "method" );
    state.refresh_observers = state.refresh_observers || method == "REMOTEVEH" ||
                              method == "firestarter" || method == "salvage" || method == "LUMBER";
    if( method == "firestarter" ) {
        if( here.inbounds( target ) ) {
            state.changed_tiles.push_back( target );
        }
        if( choices.fire_target && here.inbounds( choices.fire_target->position ) ) {
            state.changed_tiles.push_back( choices.fire_target->position );
        }
    }
    if( automatic && ( source != who.get_wielded_item() || method.empty() ||
                       method != automatic_mining_method( who, here, target ) ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const bool used = execute_owned_item_activation( who, source, method, target,
        request.get_bool( "allow_theft", false ),
        request.get_bool( "allow_wet", false ), choices );
    if( used && choices.cable_link ) {
        state.refresh_observers = true;
        const auto &link = *choices.cable_link;
        for( const auto *endpoint : {
                 &link.first, &link.destination
             } ) {
            if( *endpoint ) {
                state.changed_tiles.push_back( ( *endpoint )->position );
                state.refresh_vehicle_snapshots.push_back( ( *endpoint )->vehicle_id );
            }
        }
    }
    if( lifetime && automatic && used && who.mind().activity &&
        ( who.mind().activity.id() == ACT_PICKAXE ||
          who.mind().activity.id() == ACT_JACKHAMMER ) ) {
        state.automatic_mining_target = target;
        state.automatic_mining_terrain = here.ter( here.get_bub( target ) ).id();
        state.automatic_mining_furniture = here.furn( here.get_bub( target ) ).id();
    }
    return used;
}

bool start_insert( Character &who, map &here, const JsonObject &request )
{
    if( who.mind().activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    insert_selection selection;
    request.read( "insert", selection, true );
    item_location destination = resolve_item_source( who, here, selection.destination );
    drop_locations items;
    std::set<int64_t> seen;
    for( const auto &selected : selection.items ) {
        item_location source = resolve_item_source( who, here, selected.first );
        if( !valid_insert_item( who, destination, source ) ||
            !seen.insert( source->uid().get_value() ).second || selected.second < 0 ||
            ( source->count_by_charges() && ( selected.second == 0 || selected.second > source->charges ) ) ) {
            return false;
        }
        items.emplace_back( source, selected.second );
    }
    if( items.empty() ) {
        return false;
    }
    start_item_insert( who, destination, items, false, selection.allow_nested, true );
    return owns_inventory_activity( who );
}

bool start_reload( Character &who, map &here, const JsonObject &request )
{
    if( who.mind().activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    item_source selection_id;
    item_source target_id;
    item_source ammo_id;
    request.read( "selected", selection_id, true );
    request.read( "target", target_id, true );
    request.read( "ammo", ammo_id, true );
    item_location selected = resolve_item_source( who, here, selection_id );
    item_location target = resolve_item_source( who, here, target_id );
    item_location ammo = resolve_item_source( who, here, ammo_id );
    const int quantity = request.get_int( "quantity" );
    const int pocket = request.get_int( "pocket" );
    if( !selected || !target || !ammo || quantity <= 0 || target == ammo ||
        ammo.eventually_contains( target ) ||
        ( selected != target && !selected.eventually_contains( target ) ) ||
        target->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    const auto *ops = world != nullptr ? world->session_domain_ops() : nullptr;
    item_location base = selected;
    if( base->type->can_use( "holster" ) && ops != nullptr && ops->num_item_stacks( *base ) == 1 ) {
        base = item_location( base, &base->only_item() );
    }
    std::vector<item::reload_option> options;
    who.list_ammo( base, options, true, true );
    auto option = std::find_if( options.begin(),
    options.end(), [&]( const item::reload_option & candidate ) {
        return candidate.target == target && candidate.ammo == ammo && candidate.pocket_index == pocket;
    } );
    if( option == options.end() || quantity > option->qty() ) {
        return false;
    }
    const bool obtain = !selected.held_by( who ) && !selected->has_flag( flag_ALLOWS_REMOTE_USE );
    if( obtain && !selected->is_owned_by( who, true ) && !request.get_bool( "allow_theft", false ) ) {
        return false;
    }
    const safe_reference<Creature> actor = who.get_safe_reference();
    if( obtain ) {
        const auto target_path = reload_item_path( *selected, *target );
        const auto ammo_path = reload_item_path( *selected, *ammo );
        if( !target_path ) {
            return false;
        }
        selected = selected.obtain( who );
        if( !actor || !selected ) {
            return false;
        }
        target = reload_item_at( selected, *target_path );
        if( ammo_path ) {
            ammo = reload_item_at( selected, *ammo_path );
        }
    }
    if( !actor || !target || !ammo ) {
        return false;
    }
    if( ops != nullptr && ops->is_frozen_liquid( *ammo ) &&
        !execute_crush_frozen_liquid( who, ammo, request.get_bool( "allow_hammer", false ) ) ) {
        return false;
    }
    if( !actor || !target || !ammo ) {
        return false;
    }
    item::reload_option chosen( &who, target, ammo, pocket );
    chosen.qty( quantity );
    if( !chosen || chosen.qty() != quantity ) {
        return false;
    }
    const int extra_moves = target->get_var( "dirt", 0 ) > 7800 ? 2500 : 0;
    who.assign_activity( reload_activity_actor( std::move( chosen ), extra_moves, true ) );
    return actor && owns_inventory_activity( who );
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
