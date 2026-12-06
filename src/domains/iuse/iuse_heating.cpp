#include "domains/vehicles/radio_car_control.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const bionic_id bio_tools( "bio_tools" );
static const itype_id itype_afs_atompot( "afs_atompot" );
static const itype_id itype_atomic_coffeepot( "atomic_coffeepot" );
static const itype_id itype_fcl_atomic_coffeemaker( "fcl_atomic_coffeemaker" );
static const itype_id itype_fcl_atompot( "fcl_atompot" );
static const itype_id itype_heatpack_used( "heatpack_used" );
static const quality_id qual_HOTPLATE( "HOTPLATE" );


std::optional<int> iuse::heat_food( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::maps::has_nearby_fire( target_map( p ), p->pos_bub() ) ) {
        heat_solid_items( p, it, p->pos_bub() );
        return 0;
    } else if( ccb::domains::character::has_active_bionic( *(p),  bio_tools ) && p->get_power_level() > 10_kJ ) {
        const std::string prompt_msg =
            _( "There is no fire around; use your integrated toolset instead?" );
        const ccb::protocol::ChoiceAnswer *const bio_ans = ccb::sim::ChoiceSession::query_active(
            p->world(),
            ccb::protocol::ChoiceSpec::confirm( "iuse::heat_food_bionic", prompt_msg ) );
        if( bio_ans && !bio_ans->cancelled && bio_ans->confirmed ) {
            if( heat_solid_items( p, it, p->pos_bub() ) ) {
                ccb::domains::character::mod_power_level( *(p),  -10_kJ );
                return 0;
            }
        } else {
            p->add_msg_if_player( m_info,
                                  _( "You need to be next to a fire to heat something up with the %s." ),
                                  it->tname() );
        }
    } else {
        p->add_msg_if_player( m_info,
                              _( "You need to be next to a fire to heat something up with the %s." ),
                              it->tname() );
    }
    return std::nullopt;
}

std::optional<int> iuse::hotplate( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    }

    if( it->has_flag( flag_PSEUDO ) && it->has_quality( qual_HOTPLATE ) ) {
        return query_mounted_heating( *p, *it, pos, "HOTPLATE" ) ?
               std::optional<int>( 0 ) : std::nullopt;
    }
    if( heat_solid_items( p, it, p->pos_bub() ) ) {
        return 1;
    }
    return std::nullopt;
}

std::optional<int> iuse::hotplate_atomic( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( it->typeId() == itype_atomic_coffeepot || it->typeId() == itype_afs_atompot ||
        it->typeId() == itype_fcl_atomic_coffeemaker || it->typeId() == itype_fcl_atompot ) {
        heat_solid_items( p, it, p->pos_bub() );
    }

    return std::nullopt;
}

heating_requirements heating_requirements_for_weight( const units::mass &frozen,
        const units::mass &nfrozen, const units::volume &used_volume )
{
    // Accroding to the charge_per_use in game, microwave takes 25kJ per use, almost equal to 1000w microwave runs 2.5 minutes
    // 1*2.5*60 = 150kJ, 6*25 = 150kJ, Ithat means every use of microwave takes about 25 seconds.
    // The thermal efficiency of microwave is about 80%, 25*8.% = 20kJ, means every use of microwave, 20kJ energy is given to the food.
    // We will use water heat capacity, 4.2kJ/(kg*K), it means 20Kj can increase 120g water 40K.
    // So microwave can at least heat up 120 gram food in 25 second and cost 25kJ energy
    units::volume volume = used_volume;
    // Retain one decimal place when dividing
    int ammo = divide_round_up( int ( 3 * divide_round_up( frozen, 12_gram ) + divide_round_up( nfrozen,
        12_gram ) ), 10 );
    int time = to_moves<int>( 25_seconds * ammo );
    return {volume, ammo, time};
}

heater find_vehicle_heater( map &here, const tripoint_bub_ms &position, const item &tool )
{
    const optional_vpart_position vp = here.veh_at( position );
    if( !vp || !tool.has_quality( qual_HOTPLATE, 2 ) ) {
        return {{}, true, -1, 0, {}, true};
    }
    const auto &[fuel_type, available] = ccb::domains::vehicles::interaction::tool_ammo_available( vp->vehicle(),  here, tool.typeId() );
    return {{}, true, available, tool.type->charges_to_use(), here.get_abs( position ), true, fuel_type};
}

static std::optional<std::pair<tripoint_bub_ms, itype_id>> appliance_heater_selector( Character *p )
{
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    std::vector<ccb::protocol::ChoiceOption> app_hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        if( here.veh_at( cand ) ) {
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            app_hints.push_back( { cid, cid, true } );
        }
    }
    if( app_hints.empty() ) {
        p->add_msg_if_player( m_info, _( "There is no appliance nearby." ) );
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const app_ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::target_coord(
            "iuse::select_appliance_heater", _( "Select an appliance." ),
            std::move( app_hints ) ) );
    const std::optional<tripoint_bub_ms> pt =
        ( app_ans && !app_ans->cancelled && app_ans->target_coord )
        ? std::make_optional( here.get_bub( tripoint_abs_ms(
            app_ans->target_coord->x, app_ans->target_coord->y, app_ans->target_coord->z ) ) )
        : std::nullopt;
    if( !pt ) {
        p->add_msg_if_player( m_info, _( "You haven't selected any appliance." ) );
        return std::nullopt;
    } else {
        optional_vpart_position vp_ = here.veh_at( pt.value() );
        if( !vp_ ) {
            p->add_msg_if_player( m_info, _( "This isn't an appliance." ) );
            return std::nullopt;
        } else {
            std::map<int, itype_id> pseudo_tools;
            std::vector<bool> available;
            int n = 0;
            for( const auto&[tool_item, hk] : vp_.value().get_tools( here ) ) {
                if( tool_item.has_quality( qual_HOTPLATE, 2 ) ) {
                    pseudo_tools[n] = tool_item.typeId();
                    const heater source = find_vehicle_heater( here, *pt, tool_item );
                    available.push_back( source.available_heater >= source.heating_effect &&
                                         !source.fuel_type.is_null() );
                    n++;
                }
            }
            if( pseudo_tools.empty() ) {
                p->add_msg_if_player( m_info, _( "The appliance doesn't have a proper heater." ) );
                return std::nullopt;
            } else {
                const auto first_available = std::find( available.begin(), available.end(), true );
                if( first_available == available.end() ) {
                    p->add_msg_if_player( m_info, _( "The appliance doesn't have enough power." ) );
                    return std::nullopt;
                }
                std::vector<ccb::protocol::ChoiceOption> options;
                options.reserve( pseudo_tools.size() );
                for( const auto &[idx, id] : pseudo_tools ) {
                    options.push_back( { std::to_string( idx ), id->nname( 1 ), available[idx] } );
                }
                const ccb::protocol::ChoiceAnswer *const h_ans = ccb::sim::ChoiceSession::query_active(
                    world,
                    ccb::protocol::ChoiceSpec::select_one(
                        "iuse::mounted_heating", _( "Select a built-in heater." ),
                        std::move( options ) ) );
                int ret = ( h_ans && !h_ans->cancelled && h_ans->selected_index )
                          ? *h_ans->selected_index : -1;
                if( ret >= 0 && ( static_cast<size_t>( ret ) >= pseudo_tools.size() || !available[ret] ) ) {
                    ret = -1;
                }
                if( ret < 0 || static_cast<size_t>( ret ) >= pseudo_tools.size() ) {
                    p->add_msg_if_player( m_info, _( "You haven't selected any heater." ) );
                    return std::nullopt;
                } else {
                    return std::make_pair( pt.value(), pseudo_tools[ret] );
                }

            }

        }

    }

}

void heater::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "heating_effect", heating_effect );
    jsout.member( "loc", loc );
    jsout.member( "consume_flag", consume_flag );
    jsout.member( "pseudo_flag", pseudo_flag );
    jsout.member( "vpt", vpt );
    jsout.member( "fuel_type", fuel_type );
    jsout.end_object();
}

void heater::deserialize( const JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    data.read( "heating_effect", heating_effect );
    data.read( "loc", loc );
    data.read( "consume_flag", consume_flag );
    data.read( "pseudo_flag", pseudo_flag );
    data.read( "vpt", vpt );
    data.read( "fuel_type", fuel_type );
}

heater find_heater( Character *p, item *it, bool force_use_it )
{
    map &here = target_map( p );

    bool consume_flag = true;
    bool pseudo_flag = false;
    int available_heater = 1;
    int heating_effect = 0;
    item_location loc = item_location( *p, it );
    tripoint_abs_ms vpt;
    if( it->has_flag( flag_PSEUDO ) && it->has_quality( qual_HOTPLATE ) ) {
        pseudo_flag = true;
    }
    if( ccb::domains::maps::has_nearby_fire( here,  p->pos_bub( here ) ) && !it->has_quality( qual_HOTPLATE ) ) {
        p->add_msg_if_player( m_info, _( "You put %1$s on fire to start heating." ), it->tname() );
        return {loc, false, 1, 0, vpt, pseudo_flag};
    } else if( it->has_quality( qual_HOTPLATE ) || force_use_it ) {
        if( it->ammo_remaining( ) >= it->type->charges_to_use() ) {
            p->add_msg_if_player( m_info, _( "You use %1$s to start heating." ), loc->tname() );
        } else if( !ccb::domains::items::has_no_links( *(it) ) ) {
            p->add_msg_if_player( m_info, _( "You use %1$s to start heating." ), loc->tname() );
        } else if( it->has_flag( flag_USE_UPS ) &&
                   units::to_kilojoule( ccb::domains::character::available_ups( *(p) ) ) >= it->type->charges_to_use() ) {
            p->add_msg_if_player( m_info, _( "You use %1$s to start heating." ), loc->tname() );
        } else {
            p->add_msg_if_player( m_info, _( "The %s has been used up." ), it->tname() );
            return {loc, true, -1, 0, vpt, pseudo_flag};
        }
    } else if( !it->has_quality( qual_HOTPLATE ) ) {
        auto filter = [p, &here]( const item & e ) {
            if( e.has_quality( qual_HOTPLATE, 2 ) && e.ammo_remaining( ) >= e.type->charges_to_use() ) {
                return true;
            }
            if( e.has_quality( qual_HOTPLATE, 2 ) && ( !ccb::domains::items::has_no_links( e ) ) ) {
                if( ccb::domains::items::link( e ).t_veh->connected_battery_power_level( here ).first >= e.type->charges_to_use() ) {
                    return true;
                }
            }
            if( e.has_quality( qual_HOTPLATE, 2 ) && e.has_flag( flag_USE_UPS ) ) {
                if( units::to_kilojoule( ccb::domains::character::available_ups( *(p) ) ) >= e.type->charges_to_use() ) {
                    return true;
                }
            }
            return false;
        };
        loc = item_location();
        {
            std::vector<item_location> candidates;
            std::vector<ccb::protocol::ChoiceOption> tool_opts;
            for( const item_location &cand : p->all_items_loc() ) {
                if( cand && filter( *cand ) ) {
                    tool_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                    candidates.push_back( cand );
                }
            }
            for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
                for( item &map_it : here.i_at( pos ) ) {
                    if( filter( map_it ) ) {
                        tool_opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                        candidates.emplace_back( map_cursor( here, pos ), &map_it );
                    }
                }
            }
            if( candidates.empty() ) {
                p->add_msg_if_player(
                    m_info,
                    _( "You don't have a proper heating tool.  Try selecting an appliance with a heater." ) );
            } else {
                const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    here.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "iuse::heat_select_tool",
                        _( "Select a tool to heat (or cancel to select an appliance):" ),
                        std::move( tool_opts ) ) );
                if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                    static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                    loc = candidates[*ans->selected_index];
                }
            }
        }
        if( !loc ) {
            std::optional<std::pair<tripoint_bub_ms, itype_id>> app = appliance_heater_selector( p );
            if( !app ) {
                return {loc, true, -1, 0, vpt, pseudo_flag};
            } else {
                pseudo_flag = true;
                const item heater_item( app->second );
                const heater source = find_vehicle_heater( here, app->first, heater_item );
                if( source.available_heater >= source.heating_effect ) {
                    return source;
                } else {
                    p->add_msg_if_player( m_info, _( "The appliance doesn't have enough power." ) );
                    return {loc, true, -1, 0, vpt, pseudo_flag};
                }
            }
        }
        p->add_msg_if_player( m_info, _( "You put %1$s on %2$s to start heating." ), it->tname(),
                              loc->tname() );
    }

    heating_effect = loc->type->charges_to_use();
    if( !ccb::domains::items::has_no_links( *(loc) ) ) {
        available_heater = ccb::domains::items::link( *(loc) ).t_veh->connected_battery_power_level( here ).first;
    } else if( !loc->has_flag( flag_USE_UPS ) ) {
        available_heater = loc->ammo_remaining( );
    } else if( loc->has_flag( flag_USE_UPS ) ) {
        available_heater = units::to_kilojoule( ccb::domains::character::available_ups( *(p) ) );
    }
    // Vehicle tools are temporary, fuelled copies. Retain their actual fuel
    // for the activity after the copy has gone away.
    const itype_id fuel_type = loc->ammo_current().is_null() ?
                               loc->ammo_default() : loc->ammo_current();
    return {loc, consume_flag, available_heater, heating_effect, vpt, pseudo_flag, fuel_type};

}

drop_locations query_heating_targets( Character &who, const item &tool, const heater &heater_data,
                                      bool liquid_items, bool solid_items )
{
    Character *p = &who;
    const item *it = &tool;
    map &here = target_map( p );
    //Hotplate can only use it self as heat source
    bool multiple = ccb::domains::items::has_pocket_type( *(it),  pocket_type::CONTAINER );
    drop_locations to_heat;
    units::volume available_volume = 0_ml;
    if( multiple == false ) {
        const auto single_filter = [&here]( const item_location & itm ) {
            return ccb::domains::items::has_temperature( *( itm ) ) && !itm->has_own_flag( flag_HOT ) &&
                   ( !itm->made_of_from_type( phase_id::LIQUID ) ||
                     itm.where() == item_location::type::container ||
                     here.has_flag_furn( ter_furn_flag::TFLAG_LIQUIDCONT, itm.pos_bub( here ) ) );
        };
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> food_opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && single_filter( cand ) ) {
                food_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                item_location cand( map_cursor( here, pos ), &map_it );
                if( single_filter( cand ) ) {
                    food_opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.push_back( std::move( cand ) );
                }
            }
        }
        if( candidates.empty() ) {
            p->add_msg_if_player( m_info, _( "You don't have any appropriate food to heat up." ) );
            return {};
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            who.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::heat_single", _( "Heat up what?" ), std::move( food_opts ) ) );
        if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<std::size_t>( *ans->selected_index ) >= candidates.size() ) {
            return {};
        }
        to_heat = { { candidates[*ans->selected_index], 1 } };
    } else if( multiple == true ) {
        available_volume = ccb::domains::items::max_containable_volume( *(it) );
        ( void )available_volume;
        ( void )heater_data;
        const auto filter = [liquid_items, solid_items]( const item_location & location ) {
            return ccb::domains::items::has_temperature( *(location) ) && !location->has_own_flag( flag_HOT ) &&
                   ( ( liquid_items && location->made_of_from_type( phase_id::LIQUID ) && location.has_parent() ) ||
                     ( solid_items && !location->made_of_from_type( phase_id::LIQUID ) ) );
        };
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> heat_opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && filter( cand ) ) {
                heat_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), pickup_range ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                item_location cand( map_cursor( here, pos ), &map_it );
                if( filter( cand ) ) {
                    heat_opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.push_back( std::move( cand ) );
                }
            }
        }
        if( candidates.empty() ) {
            p->add_msg_if_player( m_info, _( "You have nothing to heat." ) );
            return {};
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            who.world(),
            ccb::protocol::ChoiceSpec::select_many(
                "iuse::heat_multi", _( "Items to heat:" ), std::move( heat_opts ) ) );
        if( ans && !ans->cancelled ) {
            for( const int idx : ans->selected_indices ) {
                if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                    to_heat.emplace_back( candidates[idx], candidates[idx]->count() );
                }
            }
        }
        if( to_heat.empty() ) {
            return {};
        }
    }
    return to_heat;
}

static bool heat_items( Character *p, item *it, bool liquid_items, bool solid_items,
                        bool force_use_it = false, const tripoint_bub_ms *mounted_position = nullptr )
{
    const std::string method = liquid_items ? ( solid_items ? "HEAT_ALL_ITEMS" : "HEAT_LIQUID_ITEMS" ) :
                               "HEAT_SOLID_ITEMS";
    if( mounted_position && it->has_flag( flag_PSEUDO ) && it->has_quality( qual_HOTPLATE ) &&
        it->type->get_use( method ) ) {
        return query_mounted_heating( *p, *it, *mounted_position, method );
    }
    p->inventory_state().inv->restack( *p );
    heater heater_data = find_heater( p, it, force_use_it );
    if( heater_data.available_heater == -1 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, _( "Never mind." ) );
        return false;
    }
    const bool multiple = ccb::domains::items::has_pocket_type( *(it),  pocket_type::CONTAINER );
    const units::volume available_volume = ccb::domains::items::max_containable_volume( *(it) );
    const drop_locations to_heat = query_heating_targets( *p, *it, heater_data, liquid_items,
        solid_items );
    if( to_heat.empty() ) {
        return false;
    }
    units::volume used_volume = 0_ml;
    units::mass frozen_weight = 0_gram;
    units::mass not_frozen_weight = 0_gram;
    for( const auto &pair : to_heat ) {
        used_volume +=  pair.first->volume( false, true, pair.second );
        units::mass item_weight = 0_gram;
        if( pair.first->count_by_charges() ) {
            const int charges_in_item = pair.first->charges;
            if( charges_in_item > 0 ) {
                item_weight = pair.first->weight( false, false ) / charges_in_item * pair.second;
            }
        } else {
            item_weight = pair.first->weight( false, false ) * pair.second;
        }
        if( pair.first->has_own_flag( flag_FROZEN ) && !pair.first->has_own_flag( flag_EATEN_COLD ) ) {
            frozen_weight += item_weight;
        } else {
            not_frozen_weight += item_weight;
        }
    }
    heating_requirements required = heating_requirements_for_weight( frozen_weight, not_frozen_weight,
        used_volume );
    if( multiple ? used_volume > available_volume : false ) {
        p->add_msg_if_player( _( "You need more space to contain these items." ) );
        return false;
    } else if( heater_data.available_heater < required.ammo * heater_data.heating_effect ) {
        p->add_msg_if_player( _( "You need more energy to heat these items." ) );
        return false;
    }
    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( *(p) );
    const std::size_t helpersize = ccb::domains::character::get_num_crafting_helpers( *(p),  3 );
    required.time *= ( 1.0f - ( helpersize / 10.0f ) );
    for( std::size_t i = 0; i < helpersize; i++ ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "%s helps with this task…" ), helpers[i]->get_name() );
    }
    p->assign_activity( heat_activity_actor( to_heat, required, heater_data ) );
    return true;
}

std::optional<int> iuse::heatpack( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You fail to activate your %s." ), it->tname() );
        return std::nullopt;
    }

    if( heat_items( p, it, false, true, true ) ) {
        it->convert( itype_heatpack_used, p );
    }
    return 0;
}

std::optional<int> iuse::heat_solid_items( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::container_type_pockets_empty( *(it) ) ) {
        p->add_msg_if_player( _( "You need an empty container to heat items." ) );
        return std::nullopt;
    }
    //If *it don't have container,such like COOK level 1 tools(tongs,spear), you can only heat one solid item a time(and can't be liquid), but no volume limit on each batch.
    if( heat_items( p, it, false, true, false, &pos ) ) {
        return 0;
    }
    return std::nullopt;
}

std::optional<int> iuse::heat_liquid_items( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::container_type_pockets_empty( *(it) ) ) {
        p->add_msg_if_player( _( "You need an empty container to heat items." ) );
        return std::nullopt;
    }
    //If *it don't have container,such like COOK level 1 tools(tongs,spear), you can only heat one solid item a time(and can't be liquid), but no volume limit on each batch.
    if( heat_items( p, it, true, false, false, &pos ) ) {
        return 0;
    }
    return std::nullopt;
}

std::optional<int> iuse::heat_all_items( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::container_type_pockets_empty( *(it) ) ) {
        p->add_msg_if_player( _( "You need an empty container to heat items." ) );
        return std::nullopt;
    }
    //If *it don't have container,such like COOK level 1 tools(tongs,spear), you can only heat one solid item a time(and can't be liquid), but no volume limit on each batch.
    if( heat_items( p, it, true, true, false, &pos ) ) {
        return 0;
    }
    return std::nullopt;
}

