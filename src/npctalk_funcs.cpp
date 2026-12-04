#include "npctalk.h" // IWYU pragma: associated

#include "domains/dialogue/dialogue_internal.h"

#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "game.h"
#include "messages.h"

static const std::string vehicle_part_service_status = "vehicle_part_service_status";

using ccb::internal::dialogue_split::execute_vehicle_part_install_service;
using ccb::internal::dialogue_split::execute_vehicle_part_remove_service;
using ccb::internal::dialogue_split::execute_vehicle_part_repair_service;
using ccb::internal::dialogue_split::marked_vehicle_part_repair_target;
using ccb::internal::dialogue_split::pick_follower_npc;
using ccb::internal::dialogue_split::vehicle_part_install_candidate;
using ccb::internal::dialogue_split::vehicle_part_repair_is_selectable;

namespace
{
void notify_or_popup( const ccb::sim::WorldRuntime *const world, const std::string &/*source*/,
                      const std::string &msg )
{
    ccb::sim::messages::push( world, m_info, "%s", msg );
}

std::optional<int> query_option_index( ccb::sim::WorldRuntime *const wr,
                                       const std::string &choice_id, const std::string &/*key*/,
                                       const std::string &prompt,
                                       std::vector<ccb::protocol::ChoiceOption> options )
{
    ccb::sim::WorldRuntime *const world_rt = wr != nullptr ? wr :
        // WAVE2-CROSS-SHARD
        ( g != nullptr ? &g->runtime() : nullptr );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world_rt,
            ccb::protocol::ChoiceSpec::select_one( choice_id, prompt, std::move( options ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ) {
        return std::nullopt;
    }
    return *ans->selected_index;
}

} // namespace

static std::optional<std::string> choose_vehicle_part_variant( ccb::sim::WorldRuntime *const world,
        const vpart_info &part )
{
    if( part.variants.size() <= 1 ) {
        return part.variant_default;
    }
    std::vector<std::string> variants;
    std::vector<ccb::protocol::ChoiceOption> options;
    for( const std::pair<const std::string, vpart_variant> &entry : part.variants ) {
        variants.push_back( entry.first );
        options.push_back( { entry.first, entry.second.get_label(), true } );
    }
    const std::optional<int> idx = query_option_index(
                                       world, "npctalk_funcs::choose_vehicle_part_variant",
                                       "vehicle_part_variant", _( "Choose cosmetic variant:" ),
                                       std::move( options ) );
    if( !idx || static_cast<std::size_t>( *idx ) >= variants.size() ) {
        return std::nullopt;
    }
    return variants[*idx];
}

static std::optional<int> choose_vehicle_part_direction( map &here, vehicle &veh,
        const tripoint_rel_ms &mount, const vpart_info &part )
{
    if( !( part.has_flag( VPFLAG_CONE_LIGHT ) || part.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
           part.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) ) {
        return 0;
    }

    const std::string dir_msg = string_format(
                                    _( "Choose a facing direction for the new %s and confirm, or cancel the installation." ),
                                    part.name() );

    const tripoint_bub_ms origin = ccb::domains::vehicles::topology::mount_to_tripoint( veh, &here, mount );
    const tripoint_abs_ms origin_abs = here.get_abs( origin );
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                         "npctalk_funcs::choose_vehicle_part_direction", dir_msg );
    spec.suggested_target = ccb::protocol::world_coord{
        origin_abs.x(), origin_abs.y(), origin_abs.z()
    };
    ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
                                       ( veh.world() != nullptr ? const_cast<ccb::sim::WorldRuntime *>( veh.world() ) :
                                         // WAVE2-CROSS-SHARD
                                         ( g != nullptr ? &g->runtime() : nullptr ) );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            wr, std::move( spec ) );
    if( !ans || ans->cancelled || !ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_bub_ms chosen = here.get_bub( tripoint_abs_ms(
                                       ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
    if( ( chosen - origin ).xy() == point_rel_ms::zero ) {
        return std::nullopt;
    }
    const point_rel_ms delta = ( chosen - origin ).xy();
    const units::angle direction = normalize( atan2( delta.raw() ) - veh.face.dir() );
    return static_cast<int>( std::lround( units::to_degrees( direction ) ) );
}

static std::optional<vehicle_part_install_candidate> choose_vehicle_part_source(
    ccb::sim::WorldRuntime *const world,
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time )
{
    if( candidates.empty() ) {
        return std::nullopt;
    }
    if( candidates.size() == 1 ) {
        return candidates.front();
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( size_t index = 0; index < candidates.size(); ++index ) {
        const vehicle_part_install_candidate &candidate = candidates[index];
        const std::string source = candidate.supplied_by_mechanic ? _( "mechanic" ) : _( "yours" );
        const std::string price = candidate.supplied_by_mechanic ?
                                  string_format( _( "part %1$s + labor %2$s = %3$s" ),
                                      format_money( candidate.item_cost ),
                                      format_money( candidate.labor_cost ),
                                      format_money( candidate.total_cost ) ) :
                                  string_format( _( "labor %s" ), format_money( candidate.labor_cost ) );
        options.push_back( {
            std::to_string( index ),
            string_format( _( "%1$s: %2$s — %3$s; %4$s" ), source,
                           candidate.location->tname(), price,
                           to_string_approx( install_time ) ),
            true
        } );
    }
    const std::optional<int> idx = query_option_index(
                                       world, "npctalk_funcs::choose_vehicle_part_source",
                                       "vehicle_part_source",
                                       _( "Choose the exact part and supplier:" ),
                                       std::move( options ) );
    if( !idx || static_cast<std::size_t>( *idx ) >= candidates.size() ) {
        return std::nullopt;
    }
    return candidates[*idx];
}

static std::vector<vehicle_part_install_candidate> choose_vehicle_part_batch_sources(
    const ccb::sim::WorldRuntime *const world,
    const std::vector<vehicle_part_install_candidate> &candidates, const size_t count )
{
    // A vehicle part can contain another matching item.  Reserve only disjoint item trees.
    std::vector<vehicle_part_install_candidate> sources;
    std::unordered_set<const item *> seen;
    for( const vehicle_part_install_candidate &candidate : candidates ) {
        item_location parent = candidate.location;
        bool nested = false;
        while( parent.where() == item_location::type::container ) {
            parent = parent.parent_item();
            if( parent && std::any_of( candidates.begin(), candidates.end(),
            [&parent]( const vehicle_part_install_candidate & other ) {
            return other.location == parent;
        } ) ) {
                nested = true;
                break;
            }
        }
        if( !nested && seen.insert( &*candidate.location ).second ) {
            sources.push_back( candidate );
        }
    }
    if( sources.empty() ) {
        notify_or_popup( world, "npctalk_funcs::choose_vehicle_part_batch_sources",
                         _( "Neither side has a tradable vehicle part available for installation." ) );
        return {};
    }
    const size_t install_count = std::min( count, sources.size() );
    if( install_count < count ) {
        const std::string shortage_prompt = string_format(
                                                _( "This area needs %1$d parts, but only %2$d are available between you and "
                                                    "the mechanic.  Installing these would leave %3$d compatible tiles unchanged." ),
                                                count, install_count, count - install_count );
        std::vector<ccb::protocol::ChoiceOption> shortage_options = {
            { "cancel", _( "Cancel installation" ), true },
            { "install", string_format( _( "Install as many as possible (%d parts)" ), install_count ), true }
        };
        const std::optional<int> shortage_ret = query_option_index(
                                                    const_cast<ccb::sim::WorldRuntime *>( world ),
                                                    "npctalk_funcs::vehicle_part_shortage",
                                                    "vehicle_part_shortage", shortage_prompt,
                                                    std::move( shortage_options ) );
        if( !shortage_ret || *shortage_ret != 1 ) {
            return {};
        }
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    std::vector<std::vector<vehicle_part_install_candidate>> orders;
    for( const bool shop_first : {
             false, true
         } ) {
        std::vector<vehicle_part_install_candidate> order = sources;
        std::stable_sort( order.begin(), order.end(),
                          [shop_first]( const vehicle_part_install_candidate & lhs,
        const vehicle_part_install_candidate & rhs ) {
            if( lhs.supplied_by_mechanic != rhs.supplied_by_mechanic ) {
                return lhs.supplied_by_mechanic == shop_first;
            }
            return lhs.total_cost < rhs.total_cost;
        } );
        order.resize( install_count );
        int64_t total_cost = 0;
        int shop_count = 0;
        for( const vehicle_part_install_candidate &source : order ) {
            total_cost += source.total_cost;
            shop_count += source.supplied_by_mechanic ? 1 : 0;
        }
        const bool valid_cost = total_cost <= std::numeric_limits<int>::max();
        const std::string label = valid_cost ?
                                  string_format( _( "%1$s: %2$d yours, %3$d from mechanic; total %4$s" ),
                                      shop_first ? _( "Buy from mechanic first" ) : _( "Use your parts first" ),
                                      install_count - shop_count, shop_count,
                                      format_money( static_cast<int>( total_cost ) ) ) :
                                  _( "The total price is too high.  Choose a smaller area." );
        options.push_back( { shop_first ? "shop_first" : "yours_first", label, valid_cost } );
        orders.push_back( std::move( order ) );
    }
    const std::optional<int> idx = query_option_index(
                                       const_cast<ccb::sim::WorldRuntime *>( world ),
                                       "npctalk_funcs::choose_vehicle_part_batch_sources",
                                       "vehicle_part_batch_sources",
                                       _( "Choose supplies for the batch installation (one part per position):" ),
                                       std::move( options ) );
    if( !idx || static_cast<std::size_t>( *idx ) >= orders.size() ) {
        return {};
    }
    return orders[*idx];
}

static npc *pick_follower_in_world( ccb::sim::WorldRuntime *const wr );

namespace ccb::internal::dialogue_split
{

void notify_or_popup_funcs( const ccb::sim::WorldRuntime *const world, const std::string &source,
                            const std::string &msg )
{
    notify_or_popup( world, source, msg );
}

npc *pick_follower_npc( ccb::sim::WorldRuntime *const world )
{
    return pick_follower_in_world( world );
}

// WAVE2-CROSS-SHARD
npc *pick_follower_npc()
{
    return pick_follower();
}

std::optional<std::string> choose_vehicle_part_variant_prompt( ccb::sim::WorldRuntime *const world,
        const vpart_info &part )
{
    return choose_vehicle_part_variant( world, part );
}

// WAVE2-CROSS-SHARD
std::optional<std::string> choose_vehicle_part_variant_prompt( const vpart_info &part )
{
    return choose_vehicle_part_variant( nullptr, part );
}

std::optional<int> choose_vehicle_part_direction_prompt( map &here, vehicle &veh,
        const tripoint_rel_ms &mount, const vpart_info &part )
{
    return choose_vehicle_part_direction( here, veh, mount, part );
}

std::optional<vehicle_part_install_candidate> choose_vehicle_part_source_prompt(
    ccb::sim::WorldRuntime *const world,
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time )
{
    return choose_vehicle_part_source( world, candidates, install_time );
}

// WAVE2-CROSS-SHARD
std::optional<vehicle_part_install_candidate> choose_vehicle_part_source_prompt(
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time )
{
    return choose_vehicle_part_source( nullptr, candidates, install_time );
}

std::vector<vehicle_part_install_candidate> choose_vehicle_part_batch_sources_prompt(
    const ccb::sim::WorldRuntime *const world,
    const std::vector<vehicle_part_install_candidate> &candidates, size_t count )
{
    return choose_vehicle_part_batch_sources( world, candidates, count );
}

} // namespace ccb::internal::dialogue_split

void talk_function::select_vehicle_part_service( npc &p )
{
    ccb::sim::WorldRuntime *const wr = p.world() != nullptr ? p.world() :
                                       // WAVE2-CROSS-SHARD
                                       ( g != nullptr ? &g->runtime() : nullptr );
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return;
    }
    map &here = wr->current_map();
    avatar &player_character = wr->u();
    p.set_value( vehicle_part_service_status, "cancelled" );
    vehicle *veh = marked_vehicle_part_repair_target( here );
    if( veh == nullptr ) {
        p.set_value( vehicle_part_service_status, "no_vehicle" );
        notify_or_popup( p.world(), "npctalk_funcs::select_vehicle_part_service",
                         _( "No eligible player vehicle is marked for service." ) );
        return;
    }

    // Checkout performs these steps too.  Finish them before retaining item locations
    // so a restock cannot remove reserved stock while its trade-ignore flags are set.
    p.shop_restock();
    ccb::domains::character::drop_invalid_inventory( p );
    const trade_item_locations trade_items = npc_trading::get_trade_item_locations( player_character, p );

    std::vector<vehicle_service_selection> selections;
    std::vector<ccb::protocol::ChoiceOption> options;
    for( int part_idx = 0; part_idx < veh->part_count(); ++part_idx ) {
        const vehicle_part &part = veh->part( part_idx );
        if( vehicle_part_repair_is_selectable( part ) ) {
            vehicle_service_selection sel;
            sel.action = vehicle_service_action::repair;
            sel.part_index = part_idx;
            options.push_back( {
                "repair:" + std::to_string( part_idx ),
                string_format( _( "Repair %s" ), part.name() ),
                true
            } );
            selections.push_back( sel );
        }
        if( !vehicle_service_removal_denial( *veh, part_idx ) ) {
            vehicle_service_selection sel;
            sel.action = vehicle_service_action::remove;
            sel.part_index = part_idx;
            options.push_back( {
                "remove:" + std::to_string( part_idx ),
                string_format( _( "Remove %s" ), part.name() ),
                true
            } );
            selections.push_back( sel );
        }
    }
    if( options.empty() ) {
        return;
    }
    const std::optional<int> picked_idx = query_option_index(
                                              wr, "npctalk_funcs::select_vehicle_part_service",
                                              "vehicle_part_service",
                                              _( "Select vehicle service action:" ),
                                              std::move( options ) );
    if( !picked_idx || static_cast<std::size_t>( *picked_idx ) >= selections.size() ) {
        return;
    }
    const vehicle_service_selection &selection = selections[*picked_idx];

    const std::string vehicle_snapshot = vehicle_service_state_snapshot( *veh );
    if( selection.action == vehicle_service_action::repair ) {
        execute_vehicle_part_repair_service(
            here, p, player_character, *veh, vehicle_snapshot, selection.part_index );
        return;
    }
    if( selection.action == vehicle_service_action::remove ) {
        execute_vehicle_part_remove_service(
            here, p, player_character, *veh, vehicle_snapshot, selection.part_index );
        return;
    }
    const bool batch = selection.action == vehicle_service_action::install_batch;
    execute_vehicle_part_install_service(
        here, p, player_character, *veh, vehicle_snapshot, trade_items, selection.part_id, batch,
        selection.mount, selection.mounts, selection.mount_level );
}

void talk_function::goto_location( npc &p )
{
    std::vector<basecamp *> camps;
    tripoint_abs_omt destination;
    ccb::sim::WorldRuntime *const wr = p.world() != nullptr ? p.world() :
                                       // WAVE2-CROSS-SHARD
                                       ( g != nullptr ? &g->runtime() : nullptr );
    if( wr == nullptr || wr->overmaps() == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    overmapbuffer &omb = *wr->overmaps();
    for( auto elem : player_character.identity().camps ) {
        if( elem == p.pos_abs_omt() ) {
            continue;
        }
        if( omb.seen( elem ) == om_vision_level::unseen ) {
            continue;
        }
        std::optional<basecamp *> camp = omb.find_camp( elem.xy() );
        if( !camp ) {
            continue;
        }
        camps.push_back( *camp );
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    for( std::size_t idx = 0; idx < camps.size(); ++idx ) {
        //~ %1$s: camp name, %2$s: coordinates of the camp
        options.push_back( {
            std::to_string( idx ),
            string_format( pgettext( "camp", "%1$s at %2$s" ),
                           camps[idx]->camp_name(), camps[idx]->camp_omt_pos().to_string() ),
            true
        } );
    }
    const int cur_loc_idx = static_cast<int>( options.size() );
    options.push_back( {
        "current_location", _( "My current location" ),
        p.pos_abs_omt() != player_character.pos_abs_omt()
    } );
    const int my_dest_idx = static_cast<int>( options.size() );
    options.push_back( {
        "my_destination", _( "My destination" ),
        !player_character.mind().omt_path.empty()
    } );
    const int cancel_idx = static_cast<int>( options.size() );
    options.push_back( { "cancel", _( "Cancel" ), true } );
    const std::optional<int> index = query_option_index(
                                         wr, "npctalk_funcs::goto_location", "goto_location",
                                         _( "Select a destination" ), std::move( options ) );
    if( !index || *index >= cancel_idx ) {
        return;
    }
    if( *index == cur_loc_idx ) {
        destination = player_character.pos_abs_omt();
    } else if( *index == my_dest_idx ) {
        // omt_path is emplaced in reverse order. So the front of the vector is our destination
        destination = player_character.mind().omt_path.front();
    } else {
        destination = camps[*index]->camp_omt_pos();
    }
    const std::vector<tripoint_abs_omt> path = omb.get_travel_path(
                p.pos_abs_omt(), destination, overmap_path_params::for_npc() ).points;
    if( destination == tripoint_abs_omt::zero || destination.is_invalid() || path.empty() ) {
        p.goal = npc::no_goal_point;
        p.mind().omt_path.clear();
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "That is not a valid destination for %s." ), p.disp_name() );
        return;
    }
    const int tiles_to_travel = path.size();
    time_duration ETA = time_between_npc_OM_moves * tiles_to_travel;
    ETA = ETA * rng_float( player_character.world(),  0.8, 1.2 ); // Add +-20% variance in our estimate
    const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
            wr,
            ccb::protocol::ChoiceSpec::confirm(
                "npctalk_funcs::goto_location_confirm",
                string_format(
                    _( "Estimated time to arrival: %1$s  \nTiles to travel: %2$d  \nIs this path and destination acceptable?" ),
                    to_string_approx( ETA ), tiles_to_travel ) ) );
    if( !confirm_ans || confirm_ans->cancelled || !confirm_ans->confirmed ) {
        p.goal = npc::no_goal_point;
        p.mind().omt_path.clear();
        return;
    }
    p.goal = destination;
    p.mind().omt_path = path;
    p.set_mission( NPC_MISSION_TRAVELLING );
    p.chatbin.first_topic = p.chatbin.talk_friend_guard;
    p.guard_pos = std::nullopt;
    p.set_attitude( NPCATT_NULL );
}

static void bionic_remove_common( npc &p, Character &patient )
{
    const bionic_collection all_bio = *patient.body_state().my_bionics;
    if( all_bio.empty() ) {
        notify_or_popup( patient.world(), "npctalk_funcs::bionic_remove",
                         string_format( _( "%s doesn't have any bionics installed…" ), patient.get_name() ) );
        return;
    }

    std::vector<itype_id> bionic_types;
    std::vector<std::string> bionic_names;
    std::vector<const bionic *> bionics;
    for( const bionic &bio : all_bio ) {
        const itype_id &bio_itype = bio.info().itype();
        if( std::find( bionic_types.begin(), bionic_types.end(), bio_itype ) == bionic_types.end() ) {
            bionic_types.push_back( bio_itype );
            if( item::type_is_defined( bio_itype ) ) {
                item tmp = item( bio_itype, calendar::turn_zero );
                bionic_names.push_back( tmp.tname() + " - " + format_money( 5000 + ( ccb::domains::items::price( tmp, true ) / 4 ) ) );
            } else {
                bionic_names.push_back( bio.id.str() + " - " + format_money( 5000 ) );
            }
            bionics.push_back( &bio );
        }
    }
    // Choose bionic if applicable
    std::vector<ccb::protocol::ChoiceOption> bio_options;
    bio_options.reserve( bionic_names.size() );
    for( size_t idx = 0; idx < bionic_names.size(); ++idx ) {
        bio_options.push_back( { bionic_types[idx].str(), bionic_names[idx], true } );
    }
    const std::optional<int> bionic_index = query_option_index(
                                                patient.world() != nullptr ? patient.world() : p.world(),
                                                "npctalk_funcs::bionic_remove", "bionic_remove",
                                                _( "Which bionic do you wish to uninstall?" ),
                                                std::move( bio_options ) );
    // Did we cancel?
    if( !bionic_index || static_cast<size_t>( *bionic_index ) >= bionics.size() ) {
        notify_or_popup( patient.world(), "npctalk_funcs::bionic_remove",
                         _( "You decide to hold off…" ) );
        return;
    }

    signed int price;
    if( item::type_is_defined( bionic_types[*bionic_index] ) ) {
        price = 5000 + ( ccb::domains::items::price( item( bionic_types[*bionic_index], calendar::turn_zero ), true ) / 4 );
    } else {
        price = 5000;
    }
    if( !npc_trading::pay_npc( p, price ) ) {
        return;
    }

    //Makes the doctor awesome at uninstalling but not perfect
    if( ccb::domains::character::can_uninstall_bionic( patient, *bionics[*bionic_index], p, false, 20 ) ) {
        ccb::domains::character::uninstall_bionic( patient, *bionics[*bionic_index], p, false, 20 );
    }
}

void talk_function::bionic_remove( npc &p )
{
    bionic_remove( p, ( p.world() != nullptr ? p.world()->player() :
                        // WAVE2-CROSS-SHARD
                        g->runtime().player() ) );
}

void talk_function::bionic_remove( npc &p, Character &patient )
{
    bionic_remove_common( p, patient );
}

void talk_function::bionic_remove_allies( npc &p )
{
    npc *patient = pick_follower_npc( p.world() );
    if( !patient ) {
        return;
    }
    bionic_remove( p, *patient );
}

static void generic_barber( ccb::sim::WorldRuntime *const wr, const std::string &mut_type )
{
    ccb::sim::WorldRuntime *const world_rt = wr != nullptr ? wr :
                                       // WAVE2-CROSS-SHARD
                                       ( g != nullptr ? &g->runtime() : nullptr );
    if( world_rt == nullptr ) {
        return;
    }
    std::string menu_text;
    if( mut_type == "hair_style" ) {
        menu_text = _( "Choose a new hairstyle" );
    } else if( mut_type == "facial_hair" ) {
        menu_text = _( "Choose a new facial hair style" );
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.push_back( { "cancel", _( "Actually…  I've changed my mind." ), true } );
    std::vector<trait_and_var> hair_muts = mutations_var_in_type( mut_type );
    Character &player_character = world_rt->player();
    trait_and_var cur_hair;
    for( const trait_and_var &elem : hair_muts ) {
        if( ccb::domains::character::has_trait_variant( player_character, elem ) ) {
            cur_hair = elem;
        }
        options.push_back( { elem.variant, elem.name(), true } );
    }
    const std::optional<int> choice = query_option_index(
                                          world_rt, "npctalk_funcs::generic_barber",
                                          "generic_barber", menu_text, std::move( options ) );
    if( !choice || *choice <= 0 || static_cast<std::size_t>( *choice ) > hair_muts.size() ) {
        return;
    }
    if( player_character.has_trait( cur_hair.trait ) ) {
        ccb::domains::character::remove_mutation( player_character, cur_hair.trait, true );
    }
    const trait_and_var &chosen = hair_muts[*choice - 1];
    player_character.set_mutation( chosen.trait, chosen.trait->variant( chosen.variant ) );
    ccb::sim::messages::push( player_character.world(),  m_info, _( "You get a trendy new cut!" ) );
}

void talk_function::barber_beard( npc &p )
{
    generic_barber( p.world(), "facial_hair" );
}

void talk_function::barber_hair( npc &p )
{
    generic_barber( p.world(), "hair_style" );
}

static npc *pick_follower_in_world( ccb::sim::WorldRuntime *const wr )
{
    if( wr == nullptr || wr->creatures() == nullptr || wr->active_map_context() == nullptr ) {
        return nullptr;
    }
    const map &here = wr->current_map();

    std::vector<npc *> followers;
    for( npc &guy : wr->creatures()->all_npcs() ) {
        const viewer *const player_view = ( guy.world() != nullptr &&
                                            guy.world()->player_view() != nullptr )
                                          ? guy.world()->player_view()
                                          : wr->player_view();
        if( guy.is_player_ally() && player_view != nullptr && player_view->sees( here, guy ) ) {
            followers.push_back( &guy );
        }
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( followers.size() );
    for( const npc *follower : followers ) {
        options.push_back( {
            std::to_string( follower->getID().get_value() ),
            follower->get_name(),
            true
        } );
    }
    const std::optional<int> idx = query_option_index(
                                       wr, "npctalk_funcs::pick_follower", "pick_follower",
                                       _( "Select a follower" ), std::move( options ) );
    if( !idx || static_cast<size_t>( *idx ) >= followers.size() ) {
        return nullptr;
    }

    return followers[*idx];
}

// WAVE2-CROSS-SHARD
npc *pick_follower()
{
    return pick_follower_in_world( g != nullptr ? &g->runtime() : nullptr );
}
