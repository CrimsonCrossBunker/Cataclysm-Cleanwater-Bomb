#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/vehicles/vehicle_power_connection.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"


using namespace ccb::internal::iuse_split;

void link_up_actor::load( const JsonObject &jo, const std::string & )
{
    optional( jo, false, "cable_length", cable_length, -1 );
    optional( jo, false, "charge_rate", charge_rate, 0_W );
    optional( jo, false, "efficiency", efficiency, 0.85f );
    optional( jo, false, "move_cost", move_cost, 5 );
    optional( jo, false, "menu_text", menu_text );
    optional( jo, false, "targets", targets, { link_state::no_link, link_state::vehicle_port } );
    optional( jo, false, "can_extend", can_extend );
}

std::unique_ptr<iuse_actor> link_up_actor::clone() const
{
    return std::make_unique<link_up_actor>( *this );
}

std::string link_up_actor::get_name() const
{
    if( !menu_text.empty() ) {
        return menu_text.translated();
    }
    return iuse_actor::get_name();
}

void link_up_actor::info( const item &it, std::vector<iteminfo> &dump ) const
{
    std::vector<std::string> targets_strings;
    bool appliance = false;
    if( targets.count( link_state::vehicle_port ) > 0 ) {
        targets_strings.emplace_back( _( "vehicle controls" ) );
        appliance = true;
    }
    if( targets.count( link_state::vehicle_battery ) > 0 ) {
        targets_strings.emplace_back( _( "vehicle battery" ) );
        appliance = true;
    }
    if( appliance ) {
        targets_strings.emplace_back( _( "appliance" ) );
    }
    if( targets.count( link_state::bio_cable ) > 0 ) {
        targets_strings.emplace_back( _( "bionic" ) );
    }
    if( targets.count( link_state::ups ) > 0 ) {
        targets_strings.emplace_back( _( "UPS" ) );
    }
    if( targets.count( link_state::solarpack ) > 0 ) {
        targets_strings.emplace_back( _( "solar pack" ) );
    }
    if( targets.count( link_state::vehicle_tow ) > 0 ) {
        dump.emplace_back( "TOOL", _( "<bold>Can tow a vehicle</bold>." ) );
    }
    if( !targets_strings.empty() ) {
        std::string targets_string = enumerate_as_string( targets_strings, enumeration_conjunction::or_ );
        dump.emplace_back( "TOOL",
                           string_format( _( "<bold>Can be plugged into</bold>: %s." ), targets_string ) );
    }

    const bool no_extensions = ccb::domains::items::cables( it ).empty();
    item dummy( it );
    ccb::domains::items::update_link_traits( dummy );

    std::string length_all_info = string_format( _( "<bold>Cable length</bold>: %d" ),
        ccb::domains::items::max_link_length( dummy ) );
    std::string length_solo_info = no_extensions ? "" : string_format( _( " (%d without extensions)" ),
        cable_length != -1 ? cable_length : dummy.type->maximum_charges() );
    dump.emplace_back( "TOOL", length_all_info, length_solo_info );

    if( charge_rate != 0_W ) {
        //~ Power in Watts. %+4.1f is a 4 digit number with 1 decimal point (ex: 4737.3 W)
        dump.emplace_back( "TOOL", _( "<bold>Wattage</bold>: " ), string_format( _( "%+4.1f W" ),
                units::to_milliwatt( charge_rate ) / 1000.f ) );
    }

    if( !can_extend.empty() ) {
        std::vector<std::string> cable_types;
        cable_types.reserve( can_extend.size() );
        for( const std::string &cable_type : can_extend ) {
            cable_types.emplace_back( cable_type == "ELECTRICAL_DEVICES" ? _( "electrical device cables" ) :
                                      itype_id( cable_type )->nname( 1 ) );
        }
        std::string cable_type_list = enumerate_as_string( cable_types, enumeration_conjunction::or_ );
        dump.emplace_back( "TOOL", string_format( _( "<bold>Can extend</bold>: %s" ), cable_type_list ) );
    }
}

namespace
{

struct link_opt_entry {
    int retval;
    bool enabled;
    std::string label;
};

void append_detach_or_respool_opt( std::vector<link_opt_entry> &prompt_options,
                                   const std::set<link_state> &targets,
                                   const bool unspooled, const bool can_detach,
                                   const bool past_respool_threshold )
{
    if( targets.count( link_state::no_link ) == 0 ) {
        return;
    }
    if( unspooled ) {
        prompt_options.push_back( { 998, true, _( "Re-spool" ) } );
    } else {
        prompt_options.push_back( {
            999, can_detach,
            past_respool_threshold ? _( "Detach and re-spool" ) : _( "Detach" )
        } );
    }
}

void build_unlinked_or_device_options( Character &who, const item &it,
                                       const std::set<link_state> &targets,
                                       const std::set<std::string> &can_extend,
                                       const bool is_cable_item, const bool unspooled,
                                       const bool has_loose_end, const bool past_respool_threshold,
                                       const vehicle *t_veh,
                                       std::string &prompt_text,
                                       std::vector<link_opt_entry> &prompt_options )
{
    prompt_text = string_format( _( "What to do with the %s?%s" ), ccb::domains::items::link_name( it ),
                                 t_veh ? string_format( _( "\nAttached to: %s" ), t_veh->name ) : "" );
    if( targets.count( link_state::vehicle_port ) > 0 ) {
        prompt_options.push_back( { 0, has_loose_end,
                                    _( "Attach to dashboard, electronics control unit or appliance" ) } );
    }
    if( targets.count( link_state::vehicle_battery ) > 0 ) {
        prompt_options.push_back( { 1, has_loose_end, _( "Attach to vehicle battery or appliance" ) } );
    }
    if( targets.count( link_state::vehicle_tow ) > 0 ) {
        prompt_options.push_back( { 10, has_loose_end, _( "Attach tow cable to towing vehicle" ) } );
        prompt_options.push_back( { 11, has_loose_end, _( "Attach tow cable to towed vehicle" ) } );
    }
    if( targets.count( link_state::bio_cable ) > 0 &&
        !ccb::domains::character::get_remote_fueled_bionic( who ).is_empty() ) {
        prompt_options.push_back( { 20, has_loose_end, _( "Attach to Cable Charger System CBM" ) } );
    }
    if( targets.count( link_state::ups ) > 0 && who.cache_has_item_with( flag_IS_UPS ) ) {
        prompt_options.push_back( { 21, has_loose_end, _( "Attach to UPS" ) } );
    }
    if( targets.count( link_state::solarpack ) > 0 ) {
        const bool has_solar_pack_on = who.worn_with_flag( flag_SOLARPACK_ON );
        if( has_solar_pack_on || who.worn_with_flag( flag_SOLARPACK ) ) {
            prompt_options.push_back( { 22, has_loose_end && has_solar_pack_on,
                                        _( "Attach to solar pack" ) } );
        }
    }
    if( !is_cable_item || !can_extend.empty() ) {
        const bool has_extensions = !unspooled && !it.all_items_top( pocket_type::CABLE ).empty();
        prompt_options.push_back( { 30, has_loose_end,
                                    is_cable_item ? _( "Extend another cable" ) : _( "Extend with another cable" ) } );
        prompt_options.push_back( { 31, has_extensions, _( "Remove cable extensions" ) } );
    }
    append_detach_or_respool_opt( prompt_options, targets, unspooled,
                                  !ccb::domains::items::has_no_links( it ), past_respool_threshold );
}

void build_connected_cable_options( Character &who, const item &it,
                                    const std::set<link_state> &targets,
                                    const std::set<std::string> &can_extend,
                                    const bool unspooled, const bool has_loose_end,
                                    const bool past_respool_threshold, const vehicle *t_veh,
                                    std::string &prompt_text,
                                    std::vector<link_opt_entry> &prompt_options )
{
    std::string state_desc_lhs;
    std::string state_desc_rhs;
    if( ccb::domains::items::link_has_state( it, link_state::no_link ) ) {
        state_desc_lhs = _( "\nAttached to " );
        if( t_veh ) {
            state_desc_rhs = ccb::domains::items::link( it ).t_veh->name;
        } else if( ccb::domains::items::link_has_state( it, link_state::bio_cable ) ) {
            state_desc_rhs = _( "Cable Charger System" );
        } else if( ccb::domains::items::link_has_state( it, link_state::ups ) ) {
            state_desc_rhs = _( "Unified Power Supply" );
        } else if( ccb::domains::items::link_has_state( it, link_state::solarpack ) ) {
            state_desc_rhs = _( "solar backpack" );
        }
    } else {
        if( ccb::domains::items::link( it ).source == link_state::bio_cable ) {
            state_desc_lhs = _( "\nConnecting Cable Charger System to " );
        } else if( ccb::domains::items::link( it ).source == link_state::ups ) {
            state_desc_lhs = _( "\nConnecting UPS to " );
        } else if( ccb::domains::items::link( it ).source == link_state::solarpack ) {
            state_desc_lhs = _( "\nConnecting solar backpack to " );
        }
        if( ccb::domains::items::link( it ).t_veh &&
            ccb::domains::items::link( it ).source != link_state::needs_reeling ) {
            state_desc_rhs = ccb::domains::items::link( it ).t_veh->name;
        } else if( ccb::domains::items::link( it ).target == link_state::bio_cable ) {
            state_desc_rhs = _( "Cable Charger System" );
        }
    }
    prompt_text = string_format( _( "What to do with the %s?%s%s" ), ccb::domains::items::link_name( it ),
                                 state_desc_lhs, state_desc_rhs );

    const bool not_ups_or_solar = !ccb::domains::items::link_has_state( it, link_state::ups ) &&
                                  !ccb::domains::items::link_has_state( it, link_state::solarpack );
    if( targets.count( link_state::vehicle_port ) > 0 ) {
        prompt_options.push_back( { 0, has_loose_end && not_ups_or_solar,
                                    _( "Attach loose end to vehicle controls or appliance" ) } );
    }
    if( targets.count( link_state::vehicle_battery ) > 0 ) {
        prompt_options.push_back( { 1, has_loose_end && not_ups_or_solar,
                                    _( "Attach loose end to vehicle battery or appliance" ) } );
    }
    if( targets.count( link_state::bio_cable ) > 0 &&
        !ccb::domains::character::get_remote_fueled_bionic( who ).is_empty() ) {
        prompt_options.push_back( { 20, has_loose_end &&
                                    !ccb::domains::items::link_has_state( it, link_state::bio_cable ),
                                    _( "Attach loose end to Cable Charger System CBM" ) } );
    }
    if( targets.count( link_state::ups ) > 0 && who.cache_has_item_with( flag_IS_UPS ) ) {
        prompt_options.push_back( { 21, has_loose_end &&
                                    ccb::domains::items::link_has_state( it, link_state::bio_cable ),
                                    _( "Attach loose end to UPS" ) } );
    }
    if( targets.count( link_state::solarpack ) > 0 ) {
        const bool has_solar_pack_on = who.worn_with_flag( flag_SOLARPACK_ON );
        if( has_solar_pack_on || who.worn_with_flag( flag_SOLARPACK ) ) {
            prompt_options.push_back( { 22, has_loose_end && has_solar_pack_on &&
                                        ccb::domains::items::link_has_state( it, link_state::bio_cable ),
                                        _( "Attach loose end to solar pack" ) } );
        }
    }
    if( !can_extend.empty() ) {
        const bool has_extensions = !unspooled && !it.all_items_top( pocket_type::CABLE ).empty();
        prompt_options.push_back( { 30, has_loose_end, _( "Extend another cable" ) } );
        prompt_options.push_back( { 31, has_extensions, _( "Remove cable extensions" ) } );
    }
    append_detach_or_respool_opt( prompt_options, targets, unspooled, true, past_respool_threshold );
}

} // namespace

int link_up_actor::query_link_action( Character &who, const item &it ) const
{
    const bool is_cable_item = it.has_flag( flag_CABLE_SPOOL );
    const bool unspooled = ccb::domains::items::link_length( it ) == -1;
    const bool has_loose_end = !unspooled && is_cable_item ?
                               ccb::domains::items::link_has_state( it, link_state::no_link ) :
                               ccb::domains::items::has_no_links( it );
    const bool past_respool_threshold = ccb::domains::items::link_length( it ) > item::LINK_RESPOOL_THRESHOLD;
    vehicle *t_veh = ccb::domains::items::has_link_data( it ) ? ccb::domains::items::link( it ).t_veh.get() :
                     nullptr;

    std::string prompt_text;
    std::vector<link_opt_entry> prompt_options;

    if( !is_cable_item || ccb::domains::items::has_no_links( it ) ) {
        build_unlinked_or_device_options( who, it, targets, can_extend, is_cable_item, unspooled,
                                          has_loose_end, past_respool_threshold, t_veh,
                                          prompt_text, prompt_options );
    } else if( ccb::domains::items::link_has_state( it, link_state::vehicle_tow ) ) {
        prompt_text = string_format( _( "What to do with the %s?%s" ), ccb::domains::items::link_name( it ),
                                     t_veh ? string_format( _( "\nAttached to: %s" ), t_veh->name ) : "" );
        prompt_options.push_back( { 10, has_loose_end &&
                                    ccb::domains::items::link( it ).target == link_state::vehicle_tow,
                                    _( "Attach loose end to towing vehicle" ) } );
        prompt_options.push_back( { 11, has_loose_end &&
                                    ccb::domains::items::link( it ).source == link_state::vehicle_tow,
                                    _( "Attach loose end to towed vehicle" ) } );
        append_detach_or_respool_opt( prompt_options, targets, unspooled, true, past_respool_threshold );
    } else {
        build_connected_cable_options( who, it, targets, can_extend, unspooled, has_loose_end,
                                       past_respool_threshold, t_veh, prompt_text, prompt_options );
    }

    if( prompt_options.empty() ) {
        return -1;
    }
    if( targets.size() == 1 ) {
        return prompt_options.front().retval;
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( prompt_options.size() );
    for( const link_opt_entry &opt : prompt_options ) {
        opts.push_back( { std::to_string( opt.retval ), opt.label, opt.enabled } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
        who.world(),
        ccb::protocol::ChoiceSpec::select_one(
            "iuse_actor::link_up_action", prompt_text, std::move( opts ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= prompt_options.size() ) {
        return -1;
    }
    const link_opt_entry &picked = prompt_options[*ans->selected_index];
    return picked.enabled ? picked.retval : -1;
}

std::optional<int> link_up_actor::use( Character *p, item &it, map *here,
                                       const tripoint_bub_ms &pos ) const
{
    if( !p ) {
        debugmsg( "%s called action link_up that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    if( targets.empty() ) {
        debugmsg( "Link up action for %s doesn't have any targets!", it.tname() );
        return std::nullopt;
    }

    const int choice = query_link_action( *p, it );
    if( choice < 0 ) {
        // Cancelled selection.
        return std::nullopt;

    } else if( choice >= 998 ) {
        detach_link( *p, form_loc( *p, here, pos, it ), false );
        return 0;
    }

    if( choice == 0 || choice == 1 ) {
        // Selection: Attach electrical cable to vehicle ports / appliances, OR vehicle batteries.
        return link_to_veh_app( p, it, choice == 0 );

    } else if( choice == 10 || choice == 11 ) {
        // Selection: Attach tow cable to towing/towed vehicle.
        return link_tow_cable( p, it, choice == 10 );

    } else if( choice == 30 ) {
        // Selection: Attach to another cable, resulting in a longer one.
        return link_extend_cable( p, it, here, pos );

    } else if( choice == 31 ) {
        // Selection: Remove all cable extensions and give the individual cables to the player.
        return remove_extensions( p, it );
    }

    if( choice == 20 ) {
        return attach_supply( *p, it, *here, link_state::bio_cable, item_location() );
    }
    if( choice == 21 || choice == 22 ) {
        const link_state supply = choice == 21 ? link_state::ups : link_state::solarpack;
        return attach_supply( *p, it, *here, supply, query_supply_device( *p, supply ) );
    }
    return std::nullopt;
}

item_location link_up_actor::query_supply_device( Character &who, link_state supply ) const
{
    if( !( who.world() != nullptr && &who == &who.world()->player() ) ) {
        return {};
    }
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( const item_location &cand : who.all_items_loc() ) {
        const bool match = cand && ( supply == link_state::ups
                                     ? cand->has_flag( flag_IS_UPS )
                                     : ( cand->has_flag( flag_SOLARPACK_ON ) && who.is_worn( *cand ) ) );
        if( match ) {
            opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    if( candidates.empty() ) {
        who.add_msg_if_player( m_info,
                               supply == link_state::ups ? _( "You need an active UPS." )
                                                         : _( "You need an unfolded solar pack." ) );
        return {};
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
        who.world(),
        ccb::protocol::ChoiceSpec::select_one(
            supply == link_state::ups ? "iuse_actor::link_ups" : "iuse_actor::link_solarpack",
            supply == link_state::ups ? _( "Choose UPS:" ) : _( "Choose solar pack:" ),
            std::move( opts ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= candidates.size() ) {
        return {};
    }
    return candidates[*ans->selected_index];
}

bool link_up_actor::can_attach_supply( Character &who, const item &cable, link_state supply,
                                       const item_location &device ) const
{
    if( !targets.count( supply ) || ccb::domains::items::link_length( cable ) == -1 ||
        ccb::domains::items::link_has_state( cable,  link_state::vehicle_tow ) ||
        ( !ccb::domains::items::has_no_links( cable ) &&
          ( !cable.has_flag( flag_CABLE_SPOOL ) || !ccb::domains::items::link_has_state( cable,  link_state::no_link ) ) ) ) {
        return false;
    }
    if( supply == link_state::bio_cable ) {
        return !device && !ccb::domains::character::get_remote_fueled_bionic( who ).is_empty() &&
               !ccb::domains::items::link_has_state( cable,  link_state::bio_cable );
    }
    if( !device || device.get_item() == &cable || !device.held_by( who ) ||
        !device->is_owned_by( who, true ) ||
        ( !ccb::domains::items::has_no_links( cable ) &&
          !ccb::domains::items::link_has_states( cable,  link_state::no_link, link_state::bio_cable ) ) ) {
        return false;
    }
    if( supply == link_state::ups ) {
        return device->has_flag( flag_IS_UPS );
    }
    return supply == link_state::solarpack && device->has_flag( flag_SOLARPACK_ON ) &&
           who.is_worn( *device );
}

std::optional<int> link_up_actor::attach_supply( Character &who, item &cable, map &here,
        link_state supply, item_location device ) const
{
    if( !can_attach_supply( who, cable, supply, device ) ) {
        return std::nullopt;
    }
    if( supply == link_state::bio_cable ) {
        if( ccb::domains::items::link_has_state( cable,  link_state::vehicle_port ) ||
            ccb::domains::items::link_has_state( cable,  link_state::vehicle_battery ) ) {
            ccb::domains::items::link( cable ).source = link_state::bio_cable;
            who.add_msg_if_player( m_good, _( "You are now plugged into the vehicle." ) );
        } else {
            if( ccb::domains::items::link_has_state( cable,  link_state::ups ) ) {
                who.add_msg_if_player( m_good, _( "You are now plugged into the UPS." ) );
            } else if( ccb::domains::items::link_has_state( cable,  link_state::solarpack ) ) {
                who.add_msg_if_player( m_good, _( "You are now plugged into the solar backpack." ) );
            } else {
                who.add_msg_if_player( m_info, _( "You attach the cable to your Cable Charger System." ) );
            }
            ccb::domains::items::link( cable ).target = link_state::bio_cable;
        }
    } else {
        if( ccb::domains::items::has_no_links( cable ) ) {
            who.add_msg_if_player( m_info, _( "You attach the cable to the %s." ), device->tname() );
        } else {
            who.add_msg_if_player( m_good, _( "You are now plugged into the %s." ), device->tname() );
        }
        ccb::domains::items::link( cable ).source = supply;
        ccb::domains::items::link( cable ).s_item_uid = device->uid().get_value();
        device->set_var( "cable", "plugged_in" );
        device.on_contents_changed();
    }
    ccb::domains::items::update_link_traits( cable,
            calendar::now( who.world() != nullptr ? who.world() : here.world() ) );
    ccb::domains::items::process( cable,  here, &who, who.pos_bub( here ) );
    who.mod_moves( -move_cost );
    return 0;
}

bool link_up_actor::valid_activation_choices( const item_activation_choices &choices,
        const time_point & ) const
{
    if( !choices.cable_link ) {
        return false;
    }
    item_activation_choices other = choices;
    other.cable_link.reset();
    return other.empty();
}

bool link_up_actor::supports_vehicle_port_link() const
{
    return targets.count( link_state::vehicle_port ) > 0;
}

bool link_up_actor::query_cable_link_choices( Character &who, map &here,
        const item_location &cable,
        cable_link_selection &selection_out ) const
{
    const std::optional<cable_link_selection> selected = query_cable_link( who, here, cable, *this );
    if( !selected ) {
        return false;
    }
    selection_out = *selected;
    return true;
}

bool link_up_actor::valid_cable_link_choice( Character &who, map &here, const item &cable,
        const cable_link_selection &selection ) const
{
    return valid_cable_link( who, here, cable, *this, selection );
}

std::optional<int> link_up_actor::use_with_choices( Character *who, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    if( !who || !here || !valid_activation_choices( choices ) ) {
        return std::nullopt;
    }
    const auto location = try_form_loc( *who, here, pos, it );
    return location ? execute_cable_link( *who, *here, *location, *this, *choices.cable_link ) :
           std::nullopt;
}

void link_up_actor::detach_link( Character &who, item_location cable, bool owned ) const
{
    if( !cable ) {
        return;
    }
    const character_action_guard lifetime( who );
    const int length = ccb::domains::items::has_link_data( *(cable) ) ? ccb::domains::items::link( *(cable) ).length : 0;
    const int moves = std::max( 0, length - item::LINK_RESPOOL_THRESHOLD ) * 200;
    if( !owned ) {
        // The local prompt reopens after detaching or reeling.
        who.assign_activity( invoke_item_activity_actor( cable, "link_up" ) );
        if( !lifetime || !cable ) {
            return;
        }
        who.mind().activity.auto_resume = true;
    }
    if( ccb::domains::items::has_link_data( *(cable) ) && ccb::domains::items::link( *(cable) ).t_veh ) {
        // Cancel out the former power draw in the vehicle display.
        vehicle &veh = *ccb::domains::items::link( *(cable) ).t_veh;
        map &here = ( who.world() != nullptr && who.world()->active_map_context() != nullptr )
                    ? who.world()->current_map()
                    : veh.world()->current_map();
        const int draw = ccb::domains::items::charge_linked_batteries( *(cable), here, veh, 0 );
        veh.linked_item_epower_this_turn += units::from_milliwatt( draw );
    }
    ccb::domains::items::reset_link( *(cable),  true, &who );
    if( ccb::domains::items::link_has_state( *(cable),  link_state::needs_reeling ) ) {
        reel_cable_activity_actor actor( moves, cable );
        if( owned ) {
            actor.bind_owner( who );
        }
        who.assign_activity( actor );
    } else {
        who.add_msg_if_player( m_info, cable->has_flag( flag_CABLE_SPOOL ) ? _( "You detach the %s." ) :
                               _( "You gather the %s up with it." ), ccb::domains::items::link_name( *(cable) ) );
    }
}

