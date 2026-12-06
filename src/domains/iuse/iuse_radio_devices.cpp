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
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_radio_mod( "radio_mod" );
static const itype_id itype_radio_on( "radio_on" );
static const weather_type_id weather_portal_storm( "portal_storm" );
static constexpr int RADIO_PER_TURN = 25;

namespace
{
map &target_map( const Character *who )
{
    if( who == nullptr || who->world() == nullptr || who->world()->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse radio device call requires character with active world map" );
    }
    return who->world()->current_map();
}

overmapbuffer &radio_overmaps( const Character *who, const item *it )
{
    const ccb::sim::WorldRuntime *const world =
        ( who != nullptr && who->world() != nullptr ) ? who->world() :
        ( it != nullptr ? it->runtime_state().world : nullptr );
    if( world == nullptr || world->overmaps() == nullptr ) {
        throw std::logic_error( "iuse radio device call requires active overmaps" );
    }
    return *world->overmaps();
}
} // namespace


void remove_radio_mod( item &it, Character &p )
{
    if( !it.has_flag( flag_RADIO_MOD ) ) {
        return;
    }
    p.add_msg_if_player( _( "You remove the radio modification from your %s." ), it.tname() );
    item mod( itype_radio_mod );
    p.i_add_or_drop( mod, 1 );
    it.unset_flag( flag_RADIO_ACTIVATION );
    it.unset_flag( flag_RADIO_MOD );
    it.unset_flag( flag_RADIOSIGNAL_1 );
    it.unset_flag( flag_RADIOSIGNAL_2 );
    it.unset_flag( flag_RADIOSIGNAL_3 );
    it.unset_flag( flag_RADIOCARITEM );
}

std::optional<int> iuse::radio_mod( Character *p, item *, const tripoint_bub_ms & )
{
    if( p == nullptr || p->world() == nullptr || p != &p->world()->player() ) {
        // Now THAT would be kinda cruel
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = p->world();

    auto filter = []( const item & itm ) {
        return itm.has_flag( flag_RADIO_MODABLE );
    };

    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && filter( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world, ccb::protocol::ChoiceSpec::select_one(
                    "iuse::radio_mod_target", _( "Modify what?" ), std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }

    if( !loc ) {
        p->add_msg_if_player( _( "You don't have that item!" ) );
        return std::nullopt;
    }
    item &modded = *loc;

    const std::string title = _( "Which signal should activate the item?" );
    std::vector<ccb::protocol::ChoiceOption> signal_options = {
        { "red", _( "\"Red\"" ), true },
        { "blue", _( "\"Blue\"" ), true },
        { "green", _( "\"Green\"" ), true },
    };
    const ccb::protocol::ChoiceAnswer *const sig_ans = ccb::sim::ChoiceSession::query_active(
        world, ccb::protocol::ChoiceSpec::select_one(
            "iuse::radio_mod", title, std::move( signal_options ) ) );
    const int choice = ( sig_ans && !sig_ans->cancelled && sig_ans->selected_index )
                       ? *sig_ans->selected_index : -1;

    flag_id newtag;
    std::string colorname;
    switch( choice ) {
        case 0:
            newtag = flag_RADIOSIGNAL_1;
            colorname = _( "\"Red\"" );
            break;
        case 1:
            newtag = flag_RADIOSIGNAL_2;
            colorname = _( "\"Blue\"" );
            break;
        case 2:
            newtag = flag_RADIOSIGNAL_3;
            colorname = _( "\"Green\"" );
            break;
        default:
            return std::nullopt;
    }

    if( modded.has_flag( flag_RADIO_MOD ) && modded.has_flag( newtag ) ) {
        p->add_msg_if_player( _( "This item has been modified this way already." ) );
        return std::nullopt;
    }

    remove_radio_mod( modded, *p );

    p->add_msg_if_player(
        _( "You modify your %1$s to listen for the %2$s activation signal on the radio." ),
        modded.tname(), colorname );
    modded.set_flag( flag_RADIO_ACTIVATION )
          .set_flag( flag_RADIOCARITEM )
          .set_flag( flag_RADIO_MOD )
          .set_flag( newtag );
    return 1;
}

std::optional<int> iuse::remove_all_mods( Character *p, item *, const tripoint_bub_ms & )
{
    if( !p ) {
        return std::nullopt;
    }

    item_location loc;
    {
        const auto has_removable_mod = []( const item & e ) {
            for( const item *it : ccb::domains::items::toolmods( e ) ) {
                if( !ccb::domains::items::is_irremovable( *it ) ) {
                    return true;
                }
            }
            return false;
        };
        map &here = target_map( p );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && has_removable_mod( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                if( has_removable_mod( map_it ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, pos ), &map_it );
                }
            }
        }
        if( candidates.empty() ) {
            ccb::sim::messages::push( here.world(), m_info,
                                      _( "You don't have any modified tools." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            here.world(), ccb::protocol::ChoiceSpec::select_one(
                "iuse::remove_all_mods", _( "Remove mods from tool?" ), std::move( opts ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
            loc = candidates[*ans->selected_index];
        }
    }

    if( !loc ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, _( "Never mind." ) );
        return std::nullopt;
    }

    if( !loc->ammo_remaining( ) || ccb::domains::character::unload( *(p),  loc ) ) {
        item *mod = ccb::domains::items::get_item_with( *(loc), 
        []( const item & e ) {
            return ccb::domains::items::is_toolmod( e ) && !ccb::domains::items::is_irremovable( e );
        } );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "You remove the %s from the tool." ), mod->tname() );
        p->i_add_or_drop( *mod );
        loc->remove_item( *mod );
        remove_radio_mod( *loc, *p );
        loc->on_contents_changed();
    }
    return 0;
}

std::optional<int> iuse::directional_antenna( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );
    // Find out if we have an active radio
    auto radios = ccb::domains::character::cache_get_items_with( *(p),  itype_radio_on );
    // If we don't wield the radio, also check on the ground
    if( radios.empty() ) {
        map_stack items = here.i_at( p->pos_bub( here ) );
        for( item &an_item : items ) {
            if( an_item.typeId() == itype_radio_on ) {
                radios.emplace_back( map_cursor( here, p->pos_bub( here ) ), &an_item );
            }
        }
    }
    if( radios.empty() ) {
        ccb::sim::messages::push( here.world(), m_info,
                                  _( "You must have an active radio to check for signal direction." ) );
        return std::nullopt;
    }
    const item radio = *radios.front();
    // Find the radio station it's tuned to (if any)
    const radio_tower_reference tref = radio_overmaps( p, it ).find_radio_station( radio.frequency );
    if( !tref ) {
        p->add_msg_if_player( m_info, _( "You can't find the direction if your radio isn't tuned." ) );
        return std::nullopt;
    }
    // Report direction.
    if( ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        const tripoint_abs_sm player_pos = p->pos_abs_sm();
        direction angle = direction_from( player_pos.xy(), tref.abs_sm_pos );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                  _( "The signal seems strongest to the %s." ), direction_name( angle ) );
        return 1;
    } else {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                  _( "Your %s doesn't seem to pick up any signal at all." ), it->tname() );
        return std::nullopt;
    }
}

// 0-100 percent chance of a character in a radio signal being obscured by static
static int radio_static_chance( const radio_tower_reference &tref )
{
    constexpr int HALF_RADIO_MIN = RADIO_MIN_STRENGTH / 2;
    const int signal_strength = tref.signal_strength;
    const int max_strength = tref.tower->strength;
    int dist = max_strength - signal_strength;
    // For towers whose strength is quite close to the min, make them act as though they are farther away
    if( RADIO_MIN_STRENGTH * 1.25 > max_strength ) {
        dist += 25;
    }
    // When we're close enough, there's no noise
    if( dist < HALF_RADIO_MIN ) {
        return 0;
    }
    // There's minimal, but increasing noise when quite close to the signal
    if( dist < RADIO_MIN_STRENGTH ) {
        return lerp( 1, 20, static_cast<float>( dist - HALF_RADIO_MIN ) / HALF_RADIO_MIN );
    }
    // Otherwise, just a rapid increase until the signal stops
    return lerp( 20, 100, static_cast<float>( dist - RADIO_MIN_STRENGTH ) /
                 ( max_strength - RADIO_MIN_STRENGTH ) );
}

std::optional<int> iuse::radio_tick( Character *p, item *it, const tripoint_bub_ms &pos )
{
    overmapbuffer &omb = radio_overmaps( p, it );
    std::string message = _( "Radio: Kssssssssssssh." );
    const radio_tower_reference tref = omb.find_radio_station( it->frequency );
    add_msg_debug( debugmode::DF_RADIO, "Set freq: %d", it->frequency );
    if( tref ) {
        point_abs_omt dbgpos = project_to<coords::omt>( tref.abs_sm_pos );
        add_msg_debug( debugmode::DF_RADIO, "found broadcast (str %d) at (%d %d)",
                       tref.signal_strength, dbgpos.x(), dbgpos.y() );
        const radio_tower *selected_tower = tref.tower;
        if( selected_tower->type == radio_type::MESSAGE_BROADCAST ) {
            message = selected_tower->message;
        } else if( selected_tower->type == radio_type::WEATHER_RADIO ) {
            const ccb::sim::WorldRuntime *const weather_world =
                ( p != nullptr && p->world() != nullptr )
                ? p->world()
                : ( it != nullptr ? it->runtime_state().world : nullptr );
            if( weather_world == nullptr || weather_world->weather() == nullptr ) {
                throw std::logic_error( "iuse::radio_tick weather forecast requires active weather" );
            }
            message = weather_forecast( *weather_world->weather(), tref.abs_sm_pos );
        }

        const city *c = omb.closest_city( tripoint_abs_sm( tref.abs_sm_pos, 0 ) ).city;
        //~ radio noise
        const std::string cityname = c == nullptr ? _( "ksssh" ) : c->name;

        replace_city_tag( message, cityname );
        int static_chance = radio_static_chance( tref );
        add_msg_debug( debugmode::DF_RADIO, "Message: '%s' at %d%% noise", message, static_chance );
        const ccb::sim::WorldRuntime *const radio_world =
            ( p != nullptr && p->world() != nullptr ) ? p->world() :
            ( it != nullptr ? it->runtime_state().world : nullptr );
        message = obscure_message( message, [&static_chance, radio_world]() -> obscure_message_action {
            if( ccb::sim::random::ratio( radio_world, static_chance, 100 ) )
            {
                // Gradually replace random characters with noise as distance increases
                if( ccb::sim::random::chance( radio_world, 3 ) &&
                    static_chance - ccb::sim::random::range( radio_world, 0, 25 ) < 50 ) {
                    // Replace with random character
                    return replace_character_randomly{};
                }
                // Replace with '#'
                return replace_character_with{'#'};
            }
            // Leave unchanged
            return do_not_replace_character{};
        }, radio_world );

        std::vector<std::string> segments = foldstring( message, RADIO_PER_TURN );
        int index = to_turn<int>( calendar::now( p ? p->world() : nullptr ) ) % segments.size();
        message = string_format( _( "radio: %s" ), segments[index] );
    }

    const ccb::sim::WorldRuntime *const world =
        p != nullptr ? p->world() : ( it != nullptr ? it->runtime_state().world : nullptr );
    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        ccb::sim::messages::push( world, m_bad, _( "Your %s goes silent for a moment." ), it->tname() );
        return std::nullopt;
    }

    sounds::ambient_sound( world, pos, 6, sounds::sound_t::electronic_speech, message );
    if( !sfx::is_channel_playing( sfx::channel::radio ) ) {
        if( ccb::sim::random::chance( world, 10 ) ) {
            sfx::play_ambient_variant_sound( world, "radio", "static", 100, sfx::channel::radio, 300, -1, 0 );
        } else if( ccb::sim::random::chance( world, 10 ) ) {
            sfx::play_ambient_variant_sound( world, "radio", "inaudible_chatter", 100, sfx::channel::radio, 300,
                                             -1, 0 );
        }
    }
    return 0;
}

std::optional<int> iuse::radio_on( Character *const p, item *it, const tripoint_bub_ms & )
{
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;

    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        ccb::sim::messages::push(
            world, m_bad, _( "Your %s doesn't seem to do anything when you try to scan frequencies." ),
            it->tname() );
        return std::nullopt;
    }

    const auto tower_desc = [world]( const int noise ) {
        if( noise == 0 ) {
            return SNIPPET.random_from_category( "radio_station_desc_noise_0", world )->translated();
        } else if( noise <= 20 ) {
            return SNIPPET.random_from_category( "radio_station_desc_noise_20", world )->translated();
        } else if( noise <= 40 ) {
            return SNIPPET.random_from_category( "radio_station_desc_noise_40", world )->translated();
        } else if( noise <= 60 ) {
            return SNIPPET.random_from_category( "radio_station_desc_noise_60", world )->translated();
        } else if( noise <= 80 ) {
            return SNIPPET.random_from_category( "radio_station_desc_noise_80", world )->translated();
        }
        return SNIPPET.random_from_category( "radio_station_desc_noise_max", world )->translated();
    };

    std::vector<radio_tower_reference> options = radio_overmaps( p, it ).find_all_radio_stations();
    if( options.empty() ) {
        const std::string msg = SNIPPET.random_from_category( "radio_scan_no_stations",
                                world )->translated();
        ccb::sim::messages::push( world, m_info, "%s", msg );
        return 1;
    }
    const std::string scan_title = _( "Select a station" );
    std::vector<std::string> station_names;
    station_names.reserve( options.size() );
    std::vector<std::string> station_descs;
    station_descs.reserve( options.size() );
    add_msg_debug( debugmode::DF_RADIO, "Radio scan:" );
    for( size_t i = 0; i < options.size(); ++i ) {
        std::string selected_text;
        const radio_tower_reference &tref = options[i];
        if( it->frequency == tref.tower->frequency ) {
            selected_text = pgettext( "radio station", " (selected)" );
        }
        //~ Selected radio station, %d is a number in sequence (1,2,3...),
        //~ %s is ' (selected)' if this is the radio station playing, else nothing
        const std::string station_name = string_format( _( "Station %d%s" ), i + 1, selected_text );
        const int noise_chance = radio_static_chance( tref );
        station_names.push_back( station_name );
        station_descs.push_back( tower_desc( noise_chance ) );
        const point_abs_omt dbgpos = project_to<coords::omt>( tref.abs_sm_pos );
        add_msg_debug( debugmode::DF_RADIO, "  %d: %d at (%d %d) str [%d/%d]", i + 1, tref.tower->frequency,
                       dbgpos.x(), dbgpos.y(), tref.signal_strength, tref.tower->strength );
    }
    std::vector<ccb::protocol::ChoiceOption> prompt_opts;
    prompt_opts.reserve( station_names.size() );
    for( size_t i = 0; i < station_names.size(); ++i ) {
        prompt_opts.push_back( {
            std::to_string( i ),
            string_format( "%s — %s", station_names[i], station_descs[i] ),
            true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const scan_ans = ccb::sim::ChoiceSession::query_active(
        world, ccb::protocol::ChoiceSpec::select_one( "iuse::radio_scan", scan_title,
            std::move( prompt_opts ) ) );
    const int sel = ( scan_ans && !scan_ans->cancelled && scan_ans->selected_index )
                    ? *scan_ans->selected_index : -1;
    if( sel >= 0 && static_cast<size_t>( sel ) < options.size() ) {
        it->frequency = options[sel].tower->frequency;
    }
    return 1;
}

std::optional<int> iuse::noise_emitter_on( Character *const p, item *it,
        const tripoint_bub_ms &pos )
{
    const ccb::sim::WorldRuntime *const world =
        p != nullptr ? p->world() : ( it != nullptr ? it->runtime_state().world : nullptr );
    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        ccb::sim::messages::push( world, m_bad, _( "Your %s goes silent for a moment." ), it->tname() );
        return std::nullopt;
    }

    sounds::sound( world, pos, 30, sounds::sound_t::alarm, _( "KXSHHHHRRCRKLKKK!" ), true, "tool",
                   "noise_emitter" );
    return 0;
}

std::optional<int> iuse::emf_passive_on( Character *const p, item *it, const tripoint_bub_ms &pos )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        ccb::sim::messages::push( p != nullptr ? p->world() : nullptr, m_bad,
                                  _( "Your %s goes silent for a moment." ), it->tname() );
        return std::nullopt;
    }

    // need to calculate distance to closest electrical thing

    // set distance as farther than the radius
    const int max = 10;
    int distance = max + 1;

    ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr )
        ? p->world()
        : ( it != nullptr ? const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr );
    if( world == nullptr || world->creatures() == nullptr ||
        world->active_map_context() == nullptr || world->weather() == nullptr ) {
        throw std::logic_error( "iuse::emf_passive_on requires active world runtime" );
    }
    creature_tracker &creatures = *world->creatures();
    map &here = world->current_map();
    // can't get a reading during a portal storm
    if( world->weather()->weather_id == weather_portal_storm ) {
        sounds::sound( world, pos, 6, sounds::sound_t::alarm,
                       _( "BEEEEE-CHHHHHHH-eeEEEEEEE-CHHHHHHHHHHHH" ), true, "tool", "emf_detector" );
        // skip continuing to check for locations
        return 0;
    }

    for( const tripoint_bub_ms &loc : closest_points_first( pos, max ) ) {
        const Creature *critter = creatures.creature_at( loc );

        // if the creature exists and is either a robot or electric
        bool found = critter != nullptr && critter->is_electrical();

        // check for an electrical field
        if( !found ) {
            for( const auto &fd : here.field_at( loc ) ) {
                if( fd.first->has_elec ) {
                    found = true;
                    break;
                }
            }
        }

        // if an electrical field or creature is nearby
        if( found ) {
            distance = rl_dist( pos, loc );
            if( distance <= 3 ) {
                sounds::sound( world, pos, 4, sounds::sound_t::alarm, _( "BEEEEEEP BEEEEEEP" ), true, "tool",
                               "emf_detector" );
            } else if( distance <= 7 ) {
                sounds::sound( world, pos, 3, sounds::sound_t::alarm, _( "BEEP BEEP" ), true, "tool",
                               "emf_detector" );
            } else if( distance <= 10 ) {
                sounds::sound( world, pos, 2, sounds::sound_t::alarm, _( "beep… beep" ), true, "tool",
                               "emf_detector" );
            }
            // skip continuing to check for locations
            return 0;
        }
    }
    return 0;
}

