#include "radio_car_control.h"
#include "sim/world/choice_session.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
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

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "character.h"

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

static const itype_id itype_battery( "battery" );
static const itype_id itype_radio_car_on( "radio_car_on" );


std::optional<int> iuse::radiocar( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = p->world();
    int choice = -1;
    item *bomb_it = ccb::domains::items::get_item_with( *(it),  []( const item & c ) {
        return c.has_flag( flag_RADIOCARITEM );
    } );
    const std::string title = _( "Using RC car:" );
    const std::string second_opt = bomb_it == nullptr ? _( "Put a bomb to car" ) : bomb_it->tname();
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "turn_on", _( "Turn on" ), true },
        { bomb_it == nullptr ? "put_bomb" : "bomb_item", second_opt, true },
    };
    const ccb::protocol::ChoiceAnswer *const rc_ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::select_one( "iuse::radiocar", title, std::move( options ) ) );
    choice = ( rc_ans && !rc_ans->cancelled && rc_ans->selected_index )
             ? *rc_ans->selected_index : -1;
    if( choice < 0 ) {
        return std::nullopt;
    }

    if( choice == 0 ) { //Turn car ON
        if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
            p->add_msg_if_player( _( "The RC car's batteries seem to be dead." ) );
            return std::nullopt;
        }

        if( !ccb::domains::items::activation_success( *( it ), world ) ) {
            p->add_msg_if_player( m_bad, _( "Your %s fails to react when you try to turn it on." ),
                                  it->tname() );
            return std::nullopt;
        }

        it->convert( itype_radio_car_on, p ).active = true;

        p->add_msg_if_player(
            _( "You turned on your RC car; now place it on the ground, and use your radio control to play." ) );

        return 0;
    }

    if( choice == 1 ) {

        if( bomb_it == nullptr ) { //arming car with bomb

            item_location loc;
            if( world != nullptr && p == &world->player() ) {
                std::vector<item_location> candidates;
                std::vector<ccb::protocol::ChoiceOption> bomb_opts;
                for( const item_location &cand : p->all_items_loc() ) {
                    if( cand && cand->has_flag( flag_RADIOCARITEM ) ) {
                        bomb_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                        candidates.push_back( cand );
                    }
                }
                if( !candidates.empty() ) {
                    const ccb::protocol::ChoiceAnswer *const bomb_ans = ccb::sim::ChoiceSession::query_active(
                        world,
                        ccb::protocol::ChoiceSpec::select_one(
                            "iuse::radiocar_arm", _( "Arm what?" ), std::move( bomb_opts ) ) );
                    if( bomb_ans && !bomb_ans->cancelled && bomb_ans->selected_index &&
                        *bomb_ans->selected_index >= 0 &&
                        static_cast<std::size_t>( *bomb_ans->selected_index ) < candidates.size() ) {
                        loc = candidates[*bomb_ans->selected_index];
                    }
                }
            }
            if( !loc ) {
                p->add_msg_if_player( m_info, _( "You don't have that item!" ) );
                return 0;
            }
            item &put = *loc;

            if( put.has_flag( flag_RADIOCARITEM ) && ( put.volume() <= 1250_ml ||
                    ( put.weight() <= 2_kilogram ) ) ) {
                p->mod_moves( -to_moves<int>( 3_seconds ) );
                p->add_msg_if_player( _( "You armed your RC car with %s." ),
                                      put.tname() );
                it->put_in( p->i_rem( &put ), pocket_type::CONTAINER );
            } else if( !put.has_flag( flag_RADIOCARITEM ) ) {
                p->add_msg_if_player( _( "You want to arm your RC car with %s?  But how?" ),
                                      put.tname() );
            } else {
                p->add_msg_if_player( _( "Your %s is too heavy or bulky for this RC car." ),
                                      put.tname() );
            }
        } else { // Disarm the car
            p->mod_moves( -to_moves<int>( 2_seconds ) );

            p->inventory_state().inv->assign_empty_invlet( *bomb_it, *p, true ); // force getting an invlet.
            p->i_add( *bomb_it );
            it->remove_item( *bomb_it );

            p->add_msg_if_player( _( "You disarmed your RC car." ) );
        }
    }

    return 1;
}

static void sendRadioSignal( Character &p, const flag_id &signal )
{
    map &here = target_map( &p );
    const character_action_guard lifetime( p );
    std::vector<item_location> receivers;
    for( const tripoint_bub_ms &point : here.points_in_radius( p.pos_bub(), MAX_VIEW_DISTANCE ) ) {
        for( item &it : here.i_at( point ) ) {
            if( ( it.has_flag( flag_RADIO_ACTIVATION ) && it.has_flag( signal ) ) ||
            ( !ccb::domains::items::empty_container( it ) && ccb::domains::items::get_item_with( it,  [&signal]( const item & inside ) {
            return inside.has_flag( signal );
            } ) ) ) {
                receivers.emplace_back( map_cursor( here, point ), &it );
            }
        }
    }
    // A receiver can transform, explode, or remove another receiver. Resolve
    // the initial signal recipients individually rather than retaining map
    // stack iterators across their native/Lua callbacks.
    for( item_location &location : receivers ) {
        if( !lifetime ) {
            return;
        }
        if( !location ) {
            continue;
        }
        const tripoint_bub_ms point = location.pos_bub( here );
        item &it = *location;
        if( it.has_flag( flag_RADIO_ACTIVATION ) && it.has_flag( signal ) ) {
            sounds::sound( p.pos_bub(), 6, sounds::sound_t::alarm, _( "beep" ), true, "misc", "beep" );
            if( it.has_flag( flag_RADIO_INVOKE_PROC ) ) {
                const auto methods = it.type->use_methods;
                const auto transform = methods.find( "transform" );
                if( transform != methods.end() ) {
                    transform->second.call( &p, it, point );
                } else if( !methods.empty() ) {
                    methods.begin()->second.call( &p, it, point );
                }
                if( !lifetime ) {
                    return;
                }
                if( location ) {
                    ccb::domains::maps::update_lum( here,  location, true );
                }
            }
        } else if( !ccb::domains::items::empty_container( it ) ) {
            item *inside = ccb::domains::items::get_item_with( it,  [&signal]( const item & candidate ) {
                return candidate.has_flag( signal );
            } );
            if( inside ) {
                item_location child( location, inside );
                sounds::sound( p.pos_bub(), 6, sounds::sound_t::alarm, _( "beep" ), true, "misc", "beep" );
                if( inside->has_flag( flag_RADIO_INVOKE_PROC ) ) {
                    inside->type->invoke( &p, *inside, &here, point );
                    if( !lifetime ) {
                        return;
                    }
                    if( child ) {
                        ccb::domains::maps::update_lum( here,  child, true );
                    }
                }
            }
        }
    }
}

std::optional<int> iuse::radiocontrol_tick( Character *p, item *it, const tripoint_bub_ms & )
{
    // A dropped controller has no operator; it must never alter the host avatar.
    if( !p ) {
        it->active = false;
        return 0;
    }
    map &here = target_map( p );
    const bool connected = radio_car_uses_controller( *p, here, *it );
    if( !connected || !has_radio_car_control( *p, here ) ) {
        it->active = false;
        if( connected ) {
            disconnect_radio_car( *p );
        }
    }
    return 0;
}

int iuse::query_radiocontrol( const Character *who, const item &controller )
{
    const char *car_action = nullptr;

    if( !controller.active ) {
        car_action = _( "Take control of RC car" );
    } else {
        car_action = _( "Stop controlling RC car" );
    }

    const std::string title = _( "What to do with the radio control?" );
    const std::vector<std::string> rc_opts = {
        car_action,
        _( "Press red button" ), _( "Press blue button" ), _( "Press green button" )
    };
    std::vector<ccb::protocol::ChoiceOption> options = {
        { controller.active ? "stop_car" : "control_car", rc_opts[0], true },
        { "red_button", rc_opts[1], true },
        { "blue_button", rc_opts[2], true },
        { "green_button", rc_opts[3], true },
    };
    ccb::sim::WorldRuntime *const world = who != nullptr ? who->world() : nullptr;
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( world,
        ccb::protocol::ChoiceSpec::select_one( "iuse::radiocontrol", title, std::move( options ) ) );
    if( !ans || ans->cancelled || !ans->selected_index ) {
        return -1;
    }
    return *ans->selected_index;

}

int iuse::query_radiocontrol( const item &controller ) // WAVE2-CROSS-SHARD
{
    return query_radiocontrol( g != nullptr ? &g->runtime().player() : nullptr, controller ); // WAVE2-CROSS-SHARD
}

std::optional<int> iuse::radiocontrol( Character *p, item *it, const tripoint_bub_ms & )
{
    return radiocontrol_action( p, it, query_radiocontrol( p, *it ) );
}

std::optional<int> iuse::radiocontrol_action( Character *p, item *it, int choice )
{
    if( !p || !it || choice < -1 || choice > 3 ) {
        return std::nullopt;
    }
    const character_action_guard lifetime( *p );
    if( !lifetime ||
        !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                  _( "Your action on the %s seems to have no effect." ), it->tname() );
        return std::nullopt;
    }

    const bool carried = p->has_item( *it );
    const item_location source = carried ? item_location( *p, it ) : item_location();
    map &here = target_map( p );
    if( choice < 0 ) {
        return 0;
    } else if( choice == 0 ) {
        if( it->active ) {
            it->active = false;
            if( radio_car_uses_controller( *p, here, *it ) ) {
                disconnect_radio_car( *p );
            }
        } else if( connect_radio_car( *p, here, *it ) ) {
            p->add_msg_if_player( m_good, _( "You take control of the RC car." ) );
            it->active = true;
        } else {
            p->add_msg_if_player( _( "No active RC cars on ground and in range." ) );
            return 1;
        }
    } else {
        const flag_id signal( "RADIOSIGNAL_" + std::to_string( choice ) );

        if( p->cache_has_item_with( flag_BOMB, [&p, &signal]( const item & it ) {
        if( it.has_flag( flag_RADIO_ACTIVATION ) && it.has_flag( signal ) ) {
                p->add_msg_if_player( m_warning,
                                      _( "The %s in your inventory would explode on this signal.  Place it down before sending the signal." ),
                                      it.display_name() );
                return true;
            }
            return false;
        } ) ) {
            return std::nullopt;
        }

        if( p->cache_has_item_with( flag_RADIO_CONTAINER, [&p, &signal]( const item & it ) {
        const item *rad_cont = ccb::domains::items::get_item_with( it,  [&signal]( const item & c ) {
            return c.has_flag( flag_BOMB ) && c.has_flag( signal );
            } );
            if( rad_cont != nullptr ) {
                p->add_msg_if_player( m_warning,
                                      _( "The %1$s in your %2$s would explode on this signal.  Place it down before sending the signal." ),
                                      rad_cont->display_name(), it.display_name() );
                return true;
            }
            return false;
        } ) ) {
            return std::nullopt;
        }

        p->add_msg_if_player( _( "Click." ) );
        sendRadioSignal( *p, signal );
        if( !lifetime ) {
            return std::nullopt;
        }
        p->mod_moves( -to_moves<int>( 2_seconds ) );
        if( carried && !source ) {
            return 0; // The signal destroyed its controller; do not bill a stale pointer.
        }
    }

    return 1;
}

std::optional<int> iuse::remoteveh_tick( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    vehicle *remote = p ? get_remote_vehicle( *p, here ) : nullptr;
    bool stop = false;
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        if( p != nullptr ) {
            p->add_msg_if_player( m_bad, _( "The remote control's battery goes dead." ) );
        }
        stop = true;

    } else if( remote == nullptr ) {
        if( p != nullptr ) {
            p->add_msg_if_player( _( "Lost contact with the vehicle." ) );
        }
        stop = true;

    } else if( remote->fuel_left( here, itype_battery ) == 0 ) {
        if( p != nullptr ) {
            p->add_msg_if_player( m_bad, _( "The vehicle's battery died." ) );
        }
        stop = true;
    }
    if( stop ) {
        it->active = false;
        if( p ) {
            set_remote_vehicle( *p, here, nullptr );
        }
    }

    return 0;
}

std::optional<int> iuse::remoteveh( Character *p, item *it, const tripoint_bub_ms & )
{
    item_activation_choices choices;
    if( !p || !query_remote_vehicle_choices( *p, *it, choices ) ) {
        return std::nullopt;
    }
    return begin_remote_vehicle_access( *p, *it, choices );
}

