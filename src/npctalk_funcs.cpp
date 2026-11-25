#include "npctalk.h" // IWYU pragma: associated

#include "domains/dialogue/dialogue_internal.h"

#include "core/ui_prompt_hook.h"
#include "overmap_ui.h"
#include "popup.h"
#include "trade_ui.h"
#include "uilist.h"
#include "veh_interact.h"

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
void notify_or_popup( const std::string &source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, msg );
    } else {
        popup( msg );
    }
}

bool confirm_yn_or_headless( const std::string &source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( msg );
}

int validate_headless_choice( const std::optional<int> &chosen,
                              const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen || *chosen < 0 ) {
        return UILIST_CANCEL;
    }
    for( const ccb::core::ui_prompt_option &opt : options ) {
        if( opt.enabled && opt.retval == *chosen ) {
            return *chosen;
        }
    }
    return UILIST_CANCEL;
}
} // namespace

static std::optional<std::string> choose_vehicle_part_variant( const vpart_info &part )
{
    if( part.variants.size() <= 1 ) {
        return part.variant_default;
    }
    std::vector<std::string> variants;
    std::vector<ccb::core::ui_prompt_option> options;
    for( const std::pair<const std::string, vpart_variant> &entry : part.variants ) {
        const int idx = static_cast<int>( variants.size() );
        variants.push_back( entry.first );
        options.push_back( { idx, entry.first, entry.second.get_label(), true } );
    }
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk_funcs::choose_vehicle_part_variant",
                             _( "Choose cosmetic variant:" ), options, true ),
                         options );
    } else {
        uilist menu;
        menu.text = _( "Choose cosmetic variant:" );
        for( const ccb::core::ui_prompt_option &opt : options ) {
            menu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
        }
        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret < 0 || chosen_ret >= static_cast<int>( variants.size() ) ) {
        return std::nullopt;
    }
    return variants[chosen_ret];
}

static std::optional<int> choose_vehicle_part_direction( map &here, vehicle &veh,
        const tripoint_rel_ms &mount, const vpart_info &part )
{
    if( !( part.has_flag( VPFLAG_CONE_LIGHT ) || part.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
           part.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) ) {
        return 0;
    }

    if( ccb::core::has_active_ui_prompt_hook() ) {
        notify_or_popup( "npctalk_funcs::choose_vehicle_part_direction",
                         string_format(
                             _( "Choose a facing direction for the new %s and confirm, or cancel the installation." ),
                             part.name() ) );
        return std::nullopt;
    }

    avatar &player_character = get_avatar();
    const tripoint_rel_ms old_view_offset = player_character.view_offset;
    const tripoint_bub_ms origin = veh.mount_to_tripoint( &here, mount );
    player_character.view_offset = origin - player_character.pos_bub( here );
    popup( _( "Choose a facing direction for the new %s and confirm, or cancel the installation." ),
           part.name() );
    const std::optional<tripoint_bub_ms> chosen = g->look_around();
    player_character.view_offset = old_view_offset;
    if( !chosen || ( *chosen - origin ).xy() == point_rel_ms::zero ) {
        return std::nullopt;
    }
    const point_rel_ms delta = ( *chosen - origin ).xy();
    const units::angle direction = normalize( atan2( delta.raw() ) - veh.face.dir() );
    return static_cast<int>( std::lround( units::to_degrees( direction ) ) );
}

static std::optional<vehicle_part_install_candidate> choose_vehicle_part_source(
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time )
{
    if( candidates.empty() ) {
        return std::nullopt;
    }
    if( candidates.size() == 1 ) {
        return candidates.front();
    }

    std::vector<ccb::core::ui_prompt_option> options;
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
            static_cast<int>( index ), std::to_string( index ),
            string_format( _( "%1$s: %2$s — %3$s; %4$s" ), source,
            candidate.location->tname(), price,
            to_string_approx( install_time ) ),
            true
        } );
    }
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk_funcs::choose_vehicle_part_source",
                             _( "Choose the exact part and supplier:" ), options, true ),
                         options );
    } else {
        uilist menu;
        menu.text = _( "Choose the exact part and supplier:" );
        for( const ccb::core::ui_prompt_option &opt : options ) {
            menu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
        }
        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret < 0 || chosen_ret >= static_cast<int>( candidates.size() ) ) {
        return std::nullopt;
    }
    return candidates[chosen_ret];
}

static std::vector<vehicle_part_install_candidate> choose_vehicle_part_batch_sources(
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
        notify_or_popup( "npctalk_funcs::choose_vehicle_part_batch_sources",
                         _( "Neither side has a tradable vehicle part available for installation." ) );
        return {};
    }
    const size_t install_count = std::min( count, sources.size() );
    if( install_count < count ) {
        const std::string shortage_prompt = string_format(
                                                _( "This area needs %1$d parts, but only %2$d are available between you and "
                                                    "the mechanic.  Installing these would leave %3$d compatible tiles unchanged." ),
                                                count, install_count, count - install_count );
        const std::vector<ccb::core::ui_prompt_option> shortage_options = {
            { 0, "cancel", _( "Cancel installation" ), true },
            { 1, "install", string_format( _( "Install as many as possible (%d parts)" ), install_count ), true }
        };
        int shortage_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            shortage_ret = validate_headless_choice(
                               ccb::core::try_headless_choose(
                                   "npctalk_funcs::vehicle_part_shortage",
                                   shortage_prompt, shortage_options, true ),
                               shortage_options );
        } else {
            uilist shortage_menu;
            shortage_menu.text = shortage_prompt;
            for( const ccb::core::ui_prompt_option &opt : shortage_options ) {
                shortage_menu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
            }
            shortage_menu.query();
            shortage_ret = shortage_menu.ret;
        }
        if( shortage_ret != 1 ) {
            return {};
        }
    }

    std::vector<ccb::core::ui_prompt_option> options;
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
        const int idx = static_cast<int>( orders.size() );
        const std::string label = valid_cost ?
                                  string_format( _( "%1$s: %2$d yours, %3$d from mechanic; total %4$s" ),
                                      shop_first ? _( "Buy from mechanic first" ) : _( "Use your parts first" ),
                                      install_count - shop_count, shop_count,
                                      format_money( static_cast<int>( total_cost ) ) ) :
                                  _( "The total price is too high.  Choose a smaller area." );
        options.push_back( { idx, shop_first ? "shop_first" : "yours_first", label, valid_cost } );
        orders.push_back( std::move( order ) );
    }
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk_funcs::choose_vehicle_part_batch_sources",
                             _( "Choose supplies for the batch installation (one part per position):" ),
                             options, true ),
                         options );
    } else {
        uilist menu;
        menu.text = _( "Choose supplies for the batch installation (one part per position):" );
        for( const ccb::core::ui_prompt_option &opt : options ) {
            menu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
        }
        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret < 0 || chosen_ret >= static_cast<int>( orders.size() ) ) {
        return {};
    }
    return orders[chosen_ret];
}

namespace ccb::internal::dialogue_split
{

void notify_or_popup_funcs( const std::string &source, const std::string &msg )
{
    notify_or_popup( source, msg );
}

bool confirm_yn_or_headless_funcs( const std::string &source, const std::string &msg )
{
    return confirm_yn_or_headless( source, msg );
}

npc *pick_follower_npc()
{
    return pick_follower();
}

std::optional<std::string> choose_vehicle_part_variant_prompt( const vpart_info &part )
{
    return choose_vehicle_part_variant( part );
}

std::optional<int> choose_vehicle_part_direction_prompt( map &here, vehicle &veh,
        const tripoint_rel_ms &mount, const vpart_info &part )
{
    return choose_vehicle_part_direction( here, veh, mount, part );
}

std::optional<vehicle_part_install_candidate> choose_vehicle_part_source_prompt(
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time )
{
    return choose_vehicle_part_source( candidates, install_time );
}

std::vector<vehicle_part_install_candidate> choose_vehicle_part_batch_sources_prompt(
    const std::vector<vehicle_part_install_candidate> &candidates, size_t count )
{
    return choose_vehicle_part_batch_sources( candidates, count );
}

} // namespace ccb::internal::dialogue_split

void talk_function::select_vehicle_part_service( npc &p )
{
    map &here = get_map();
    avatar &player_character = get_avatar();
    p.set_value( vehicle_part_service_status, "cancelled" );
    vehicle *veh = marked_vehicle_part_repair_target( here );
    if( veh == nullptr ) {
        p.set_value( vehicle_part_service_status, "no_vehicle" );
        notify_or_popup( "npctalk_funcs::select_vehicle_part_service",
                         _( "No eligible player vehicle is marked for service." ) );
        return;
    }

    // Checkout performs these steps too.  Finish them before retaining item locations
    // so a restock cannot remove reserved stock while its trade-ignore flags are set.
    p.shop_restock();
    p.drop_invalid_inventory();
    const trade_ui::item_locations_t trade_items = trade_ui::get_item_locations( player_character, p );
    std::set<itype_id> available_base_items;
    for( const item_location &location : trade_items.you ) {
        if( location ) {
            available_base_items.insert( location->typeId() );
        }
    }
    for( const item_location &location : trade_items.trader ) {
        if( location ) {
            available_base_items.insert( location->typeId() );
        }
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return;
    }
    const std::optional<veh_interact::service_selection> selection =
        veh_interact::select_service_action_at_grid( here, *veh, available_base_items,
    []( const map &, const vehicle_part & part ) {
        return vehicle_part_repair_is_selectable( part );
    } );
    if( !selection ) {
        return;
    }

    const std::string vehicle_snapshot = vehicle_service_state_snapshot( *veh );
    if( selection->action == veh_interact::service_action::repair ) {
        execute_vehicle_part_repair_service(
            here, p, player_character, *veh, vehicle_snapshot, selection->part_index );
        return;
    }
    if( selection->action == veh_interact::service_action::remove ) {
        execute_vehicle_part_remove_service(
            here, p, player_character, *veh, vehicle_snapshot, selection->part_index );
        return;
    }
    const bool batch = selection->action == veh_interact::service_action::install_batch;
    execute_vehicle_part_install_service(
        here, p, player_character, *veh, vehicle_snapshot, trade_items, selection->part_id, batch,
        selection->mount, selection->mounts, selection->mount_level );
}

void talk_function::goto_location( npc &p )
{
    int i = 0;
    std::vector<basecamp *> camps;
    tripoint_abs_omt destination;
    Character &player_character = get_player_character();
    for( auto elem : player_character.camps ) {
        if( elem == p.pos_abs_omt() ) {
            continue;
        }
        if( overmap_buffer.seen( elem ) == om_vision_level::unseen ) {
            continue;
        }
        std::optional<basecamp *> camp = overmap_buffer.find_camp( elem.xy() );
        if( !camp ) {
            continue;
        }
        basecamp *temp_camp = *camp;
        camps.push_back( temp_camp );
    }
    std::vector<ccb::core::ui_prompt_option> options;
    for( const basecamp *iter : camps ) {
        //~ %1$s: camp name, %2$s: coordinates of the camp
        options.push_back( {
            i++, std::to_string( i ),
            string_format( pgettext( "camp", "%1$s at %2$s" ),
            iter->camp_name(), iter->camp_omt_pos().to_string() ),
            true
        } );
    }
    options.push_back( {
        i++, "current_location", _( "My current location" ),
        p.pos_abs_omt() != player_character.pos_abs_omt()
    } );
    options.push_back( {
        i++, "my_destination", _( "My destination" ),
        !player_character.omt_path.empty()
    } );
    options.push_back( { i, "cancel", _( "Cancel" ), true } );
    int index = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        index = validate_headless_choice(
                    ccb::core::try_headless_choose(
                        "npctalk_funcs::goto_location", _( "Select a destination" ), options, true ),
                    options );
    } else {
        uilist selection_menu;
        selection_menu.text = _( "Select a destination" );
        for( const ccb::core::ui_prompt_option &opt : options ) {
            selection_menu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
        }
        selection_menu.selected = 0;
        selection_menu.query();
        index = selection_menu.ret;
    }
    if( index < 0 || index >= i ) {
        return;
    }
    if( index == static_cast<int>( camps.size() ) ) {
        destination = player_character.pos_abs_omt();
    } else if( index == static_cast<int>( camps.size() ) + 1 ) {
        // This looks nuts, but omt_path is emplaced in reverse order. So the front of the vector is our destination
        destination = player_character.omt_path.front();
    } else {
        const basecamp *selected_camp = camps[index];
        destination = selected_camp->camp_omt_pos();
    }
    p.goal = destination;
    p.omt_path = overmap_buffer.get_travel_path( p.pos_abs_omt(), p.goal,
        overmap_path_params::for_npc() ).points;
    if( destination == tripoint_abs_omt::zero || destination.is_invalid() ||
        p.omt_path.empty() ) {
        p.goal = npc::no_goal_point;
        p.omt_path.clear();
        add_msg( m_info, _( "That is not a valid destination for %s." ), p.disp_name() );
        return;
    }
    if( !ccb::core::has_active_ui_prompt_hook() ) {
        g->follower_path_to_show = &p; // Necessary for overmap display in tiles version...
        ui::omap::display_npc_path( p.pos_abs_omt(), p.omt_path );
        g->follower_path_to_show = nullptr;
    }
    int tiles_to_travel = p.omt_path.size();
    time_duration ETA = time_between_npc_OM_moves * tiles_to_travel;
    ETA = ETA * rng_float( 0.8, 1.2 ); // Add +-20% variance in our estimate
    if( !confirm_yn_or_headless(
            "npctalk_funcs::goto_location_confirm",
            string_format(
                _( "Estimated time to arrival: %1$s  \nTiles to travel: %2$d  \nIs this path and destination acceptable?" ),
                to_string_approx( ETA ), tiles_to_travel ) ) ) {
        p.goal = npc::no_goal_point;
        p.omt_path.clear();
        return;
    }
    p.set_mission( NPC_MISSION_TRAVELLING );
    p.chatbin.first_topic = p.chatbin.talk_friend_guard;
    p.guard_pos = std::nullopt;
    p.set_attitude( NPCATT_NULL );
}

static void bionic_remove_common( npc &p, Character &patient )
{
    const bionic_collection all_bio = *patient.my_bionics;
    if( all_bio.empty() ) {
        notify_or_popup( "npctalk_funcs::bionic_remove",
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
                bionic_names.push_back( tmp.tname() + " - " + format_money( 5000 + ( tmp.price( true ) / 4 ) ) );
            } else {
                bionic_names.push_back( bio.id.str() + " - " + format_money( 5000 ) );
            }
            bionics.push_back( &bio );
        }
    }
    // Choose bionic if applicable
    int bionic_index = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( bionic_names.size() );
        for( size_t idx = 0; idx < bionic_names.size(); ++idx ) {
            options.push_back( {
                static_cast<int>( idx ), bionic_types[idx].str(), bionic_names[idx], true
            } );
        }
        bionic_index = validate_headless_choice(
                           ccb::core::try_headless_choose(
                               "npctalk_funcs::bionic_remove",
                               _( "Which bionic do you wish to uninstall?" ), options, true ),
                           options );
    } else {
        bionic_index = uilist( _( "Which bionic do you wish to uninstall?" ), bionic_names );
    }
    // Did we cancel?
    if( bionic_index < 0 || static_cast<size_t>( bionic_index ) >= bionics.size() ) {
        notify_or_popup( "npctalk_funcs::bionic_remove", _( "You decide to hold off…" ) );
        return;
    }

    signed int price;
    if( item::type_is_defined( bionic_types[bionic_index] ) ) {
        price = 5000 + ( item( bionic_types[bionic_index], calendar::turn_zero ).price( true ) / 4 );
    } else {
        price = 5000;
    }
    if( !npc_trading::pay_npc( p, price ) ) {
        return;
    }

    //Makes the doctor awesome at uninstalling but not perfect
    if( patient.can_uninstall_bionic( *bionics[bionic_index], p, false, 20 ) ) {
        patient.uninstall_bionic( *bionics[bionic_index], p, false, 20 );
    }
}

void talk_function::bionic_remove( npc &p )
{
    bionic_remove( p, get_player_character() );
}

void talk_function::bionic_remove( npc &p, Character &patient )
{
    bionic_remove_common( p, patient );
}

void talk_function::bionic_remove_allies( npc &p )
{
    npc *patient = pick_follower_npc();
    if( !patient ) {
        return;
    }
    bionic_remove( p, *patient );
}

static void generic_barber( const std::string &mut_type )
{
    std::string menu_text;
    if( mut_type == "hair_style" ) {
        menu_text = _( "Choose a new hairstyle" );
    } else if( mut_type == "facial_hair" ) {
        menu_text = _( "Choose a new facial hair style" );
    }
    int index = 0;
    std::vector<ccb::core::ui_prompt_option> options;
    options.push_back( { index, "cancel", _( "Actually…  I've changed my mind." ), true } );
    std::vector<trait_and_var> hair_muts = mutations_var_in_type( mut_type );
    Character &player_character = get_player_character();
    trait_and_var cur_hair;
    for( const trait_and_var &elem : hair_muts ) {
        if( player_character.has_trait_variant( elem ) ) {
            cur_hair = elem;
        }
        index += 1;
        options.push_back( { index, elem.variant, elem.name(), true } );
    }
    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        choice = validate_headless_choice(
                     ccb::core::try_headless_choose(
                         "npctalk_funcs::generic_barber", menu_text, options, true ),
                     options );
    } else {
        uilist hair_menu;
        hair_menu.text = menu_text;
        hair_menu.addentry( 0, true, 'q', options.front().label );
        for( size_t i = 1; i < options.size(); ++i ) {
            hair_menu.addentry( options[i].retval, options[i].enabled, MENU_AUTOASSIGN, options[i].label );
        }
        hair_menu.query();
        choice = hair_menu.ret;
    }
    if( choice <= 0 || static_cast<std::size_t>( choice ) > hair_muts.size() ) {
        return;
    }
    if( player_character.has_trait( cur_hair.trait ) ) {
        player_character.remove_mutation( cur_hair.trait, true );
    }
    const trait_and_var &chosen = hair_muts[choice - 1];
    player_character.set_mutation( chosen.trait, chosen.trait->variant( chosen.variant ) );
    add_msg( m_info, _( "You get a trendy new cut!" ) );
}

void talk_function::barber_beard( npc &/*p*/ )
{
    generic_barber( "facial_hair" );
}

void talk_function::barber_hair( npc &/*p*/ )
{
    generic_barber( "hair_style" );
}

npc *pick_follower()
{
    const map &here = get_map();

    std::vector<npc *> followers;
    std::vector<tripoint_bub_ms> locations;

    for( npc &guy : g->all_npcs() ) {
        if( guy.is_player_ally() && get_player_view().sees( here, guy ) ) {
            followers.push_back( &guy );
            locations.push_back( guy.pos_bub() );
        }
    }

    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( followers.size() );
        for( size_t i = 0; i < followers.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ),
                std::to_string( followers[i]->getID().get_value() ),
                followers[i]->get_name(),
                true
            } );
        }
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk_funcs::pick_follower", _( "Select a follower" ), options, true ),
                         options );
    } else {
        pointmenu_cb callback( locations );

        uilist menu;
        menu.text = _( "Select a follower" );
        menu.callback = &callback;

        for( const npc *p : followers ) {
            menu.addentry( -1, true, MENU_AUTOASSIGN, p->get_name() );
        }

        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret < 0 || static_cast<size_t>( chosen_ret ) >= followers.size() ) {
        return nullptr;
    }

    return followers[ chosen_ret ];
}
