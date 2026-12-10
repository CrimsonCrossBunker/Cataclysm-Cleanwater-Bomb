#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_hvac_climate.h"
#include "domains/vehicles/vehicle_hydronic_boiler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/map/line.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "item.h"
#include "protocol/command.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{

const itype_id water_type( "water" );
const itype_id clean_water_type( "water_clean" );

struct hvac_menu_choice {
    std::string id;
    std::string label;
    std::string desc;
    bool enabled = true;
    int hotkey = 0;
};

int prompt_select_index( ccb::sim::WorldRuntime *wr, const char *choice_id,
                         const std::string &title, const std::vector<hvac_menu_choice> &choices,
                         int initial_selected = 0, bool desc_enabled = false )
{
    if( choices.empty() ) {
        return -1;
    }
    if( ccb::sim::active_choice_session( wr ) != nullptr ) {
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.reserve( choices.size() );
        for( const hvac_menu_choice &choice : choices ) {
            const std::string text = choice.desc.empty() ?
                                     choice.label : choice.label + " (" + choice.desc + ")";
            opts.push_back( { choice.id, text, choice.enabled } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::select_one( choice_id, title, std::move( opts ) ) );
        if( ans == nullptr || ans->cancelled ) {
            return -1;
        }
        if( !ans->selected_id.empty() ) {
            for( size_t i = 0; i < choices.size(); ++i ) {
                if( choices[i].id == ans->selected_id ) {
                    return static_cast<int>( i );
                }
            }
        }
        if( ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < choices.size() ) {
            return *ans->selected_index;
        }
        return -1;
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( choices.size() );
    for( size_t i = 0; i < choices.size(); ++i ) {
        menu_opts.emplace_back(
            static_cast<int>( i ), choices[i].id, choices[i].label,
            choices[i].enabled, choices[i].hotkey, choices[i].desc );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = title;
    cfg.allow_cancel = true;
    cfg.desc_enabled = desc_enabled;
    cfg.hilight_disabled = true;
    cfg.initial_selected = std::clamp( initial_selected, 0,
                                       static_cast<int>( choices.size() ) - 1 );
    const int ret = ccb::sim::prompts::choose_gameplay_menu( choice_id, cfg, menu_opts );
    if( ret < 0 || static_cast<size_t>( ret ) >= choices.size() ) {
        return -1;
    }
    return ret;
}

void choose_thermostat( Character &who, map &here, const vpart_reference &part, bool cabin )
{
    item_location unit = part.vehicle().part_base( part.part_index() );
    if( !unit ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr =
        ccb::internal::vehicle_hvac::resolve_hvac_world( here, &part.vehicle() );
    const int old_setpoint = static_cast<int>( unit->get_var( "hvac_setpoint", 22.0 ) );
    const std::vector<hvac_menu_choice> mode_choices = {
        { "off", cabin ? _( "Off" ) : ccb::internal::vehicle_hvac::split_hvac_power_action( part.part() ), "", true, cabin ? 'o' : 'p' },
        { "cooling", _( "Cooling" ), "", true, 'c' },
        { "heating", _( "Heating" ), "", true, 'h' },
        { "eco", _( "Energy saver (wider temperature range)" ), "", true, 'e' },
        { "auto", _( "Automatic" ), "", true, 'a' }
    };
    const int mode = prompt_select_index(
                         wr, "vehicle_hvac::thermostat_mode",
                         string_format( _( "Climate control (set to %d C)" ), old_setpoint ),
                         mode_choices );
    if( mode < 0 ) {
        return;
    }
    if( mode == 0 ) {
        if( cabin ) {
            unit->set_var( "hvac_mode", 0 );
        } else {
            ccb::internal::vehicle_hvac::toggle_split_hvac( who, here, part );
        }
        return;
    }
    std::vector<hvac_menu_choice> setpoint_choices;
    for( int c = 16; c <= 30; ++c ) {
        setpoint_choices.push_back( { std::to_string( c ), string_format( _( "%d C" ), c ), "", true, 0 } );
    }
    const int sp_idx = prompt_select_index(
                           wr, "vehicle_hvac::thermostat_setpoint",
                           _( "Set target temperature" ), setpoint_choices,
                           std::clamp( old_setpoint, 16, 30 ) - 16 );
    if( sp_idx < 0 ) {
        return;
    }
    if( !cabin && !ccb::internal::vehicle_hvac::set_split_hvac_enabled( who, here, part, true ) ) {
        return;
    }
    unit->set_var( "hvac_mode", mode );
    unit->set_var( "hvac_setpoint", 16 + sp_idx );
    if( !cabin ) {
        ccb::internal::vehicle_hvac::update_split_hvac(
            here, part, ccb::internal::vehicle_hvac::resolve_hvac_outside_celsius( wr ) );
    }
}

void consume_link_material( Character &who, const map &here, const tripoint_bub_ms &source,
                            const tripoint_abs_ms &end, item &unit )
{
    std::pair<itype_id, int> materials[] = {
        { itype_id( "pipe" ), ccb::internal::vehicle_hvac::hvac_pipe_span },
        { itype_id( "cu_pipe" ), ccb::internal::vehicle_hvac::hvac_pipe_span },
        { itype_id( "hd_pipe" ), ccb::internal::vehicle_hvac::hvac_pipe_span },
        { itype_id( "pipe_cpvc" ), ccb::internal::vehicle_hvac::hvac_pipe_span },
        { itype_id( "hose" ), ccb::internal::vehicle_hvac::hvac_hose_span },
        { itype_id( "makeshift_hose" ), ccb::internal::vehicle_hvac::hvac_hose_span },
        { itype_id( "hose_garden" ), ccb::internal::vehicle_hvac::hvac_hose_span }
    };
    const item_location wielded = who.get_wielded_item();
    if( wielded ) {
        const auto held = std::find_if( std::begin( materials ), std::end( materials ),
        [&wielded]( const auto & entry ) {
            return wielded->typeId() == entry.first;
        } );
        if( held != std::end( materials ) ) {
            std::iter_swap( std::begin( materials ), held );
        }
    }
    const int distance = square_dist( source.xy(), here.get_bub( end ).xy() );
    for( const auto &[material, span] : materials ) {
        const int quantity = divide_round_up( distance, span );
        if( !who.has_amount( material, quantity ) ) {
            continue;
        }
        auto used = who.use_amount( material, quantity );
        if( used.size() == static_cast<std::size_t>( quantity ) ) {
            set_hvac_link( unit, end, material, quantity );
            return;
        }
        for( item &piece : used ) {
            who.i_add_or_drop( piece );
        }
    }
    who.add_msg_if_player( _( "You need enough pipe or hose to reach that unit." ) );
}

void choose_hvac_link( Character &who, map &here, const tripoint_bub_ms &source,
                       item &unit, bool radiator )
{
    if( unit.has_var( "hvac_link" ) ) {
        return;
    }
    if( !is_hvac_indoors( here, source ) ) {
        who.add_msg_if_player( radiator ? _( "Install the radiator indoors before connecting it." ) :
                               _( "Install the indoor air conditioner inside before connecting it." ) );
        return;
    }
    std::vector<tripoint_abs_ms> endpoints;
    std::vector<hvac_menu_choice> choices;
    for( const tripoint_bub_ms &p : here.points_in_radius(
             source, ccb::internal::vehicle_hvac::hvac_link_range ) ) {
        if( !here.inbounds( p ) || p == source || ( !radiator && is_hvac_indoors( here, p ) ) ) {
            continue;
        }
        const optional_vpart_position v = here.veh_at( p );
        const tripoint_abs_ms abs = here.get_abs( p );
        if( v && ccb::internal::vehicle_hvac::hvac_part_at(
                v->vehicle(), abs, radiator ? "HYDRONIC_BOILER" : "SPLIT_HVAC_OUTDOOR" ) >= 0 ) {
            const int index = static_cast<int>( endpoints.size() );
            endpoints.push_back( abs );
            const int distance = square_dist( source.xy(), p.xy() );
            choices.push_back( {
                std::to_string( index ),
                string_format( _( "%s (%d tiles away)" ), v->vehicle().name, distance ),
                string_format( _( "Use %d rigid pipe section(s) or %d hose length(s)." ),
                               divide_round_up( distance, ccb::internal::vehicle_hvac::hvac_pipe_span ),
                               divide_round_up( distance, ccb::internal::vehicle_hvac::hvac_hose_span ) ),
                true, 0
            } );
        }
    }
    if( endpoints.empty() ) {
        who.add_msg_if_player( radiator ? _( "No installed boiler is in range." ) :
                               _( "No outdoor air conditioner is in range." ) );
        return;
    }
    ccb::sim::WorldRuntime *const wr = ccb::internal::vehicle_hvac::resolve_hvac_world( here );
    const int chosen = prompt_select_index(
                           wr, "vehicle_hvac::link_endpoint",
                           radiator ? _( "Connect radiator to boiler" ) :
                           _( "Connect indoor and outdoor units" ),
                           choices, 0, true );
    if( chosen >= 0 ) {
        consume_link_material( who, here, source, endpoints[chosen], unit );
    }
}

void disconnect_hvac( Character &who, item &unit )
{
    if( !unit.has_var( "hvac_link" ) ) {
        return;
    }
    // Old saves only recorded the destination. Recover one pipe from those links.
    const itype_id material( unit.get_var( "hvac_link_material", "pipe" ) );
    const int quantity = static_cast<int>( std::clamp( unit.get_var( "hvac_link_quantity", 1.0 ),
                                           0.0,
                                           static_cast<double>(
                                               ccb::internal::vehicle_hvac::hvac_link_range ) ) );
    if( material.is_valid() ) {
        for( int remaining = quantity; remaining > 0; --remaining ) {
            item recovered( material );
            if( !who.i_add_or_drop( recovered ) ) {
                unit.set_var( "hvac_link_quantity", remaining );
                who.add_msg_if_player( _( "Make room for the remaining pipe or hose first." ) );
                return;
            }
        }
    }
    unit.erase_var( "hvac_link" );
    unit.erase_var( "hvac_link_material" );
    unit.erase_var( "hvac_link_quantity" );
    unit.erase_var( "hvac_output" );
}

void operate_boiler( Character &who, map &here, item &boiler )
{
    ccb::sim::WorldRuntime *const wr = ccb::internal::vehicle_hvac::resolve_hvac_world( here );
    const double ambient_c = ccb::internal::vehicle_hvac::resolve_hvac_outside_celsius( wr );
    const double water_c = boiler.get_var( "hvac_water_c", ambient_c );
    const bool wood = boiler.typeId() == ccb::internal::vehicle_hvac::wood_boiler_id();
    const item water_sample( water_type );
    const int per_liter = ccb::domains::items::charges_per_volume(
                            water_sample, units::from_milliliter( 1000 ) );
    if( per_liter <= 0 ) {
        return;
    }
    const double liters = boiler.get_var( "hvac_water_l", 0.0 );
    const int capacity = ccb::internal::vehicle_hvac::boiler_capacity_liters( boiler );
    const int empty = static_cast<int>( ( capacity - liters ) * per_liter + 0.0001 );
    std::vector<hvac_menu_choice> choices;
    std::vector<int> ops;
    if( !wood ) {
        choices.push_back( { "off", _( "Turn off" ), "", true, 'o' } );
        ops.push_back( 0 );
        choices.push_back( { "heat", _( "Heat the radiator loop" ), "", liters > 0, 'h' } );
        ops.push_back( 1 );
        choices.push_back( { "boil", _( "Boil the water, then switch off" ), "", liters > 0, 'b' } );
        ops.push_back( 2 );
    }
    choices.push_back( { "fill", _( "Add water from carried containers" ), "", empty > 0, 'f' } );
    ops.push_back( 3 );
    choices.push_back( { "draw", _( "Draw water into a container" ), "", liters > 0, 'd' } );
    ops.push_back( 4 );
    const int chosen = prompt_select_index(
                           wr, "vehicle_hvac::boiler_action",
                           string_format( _( "Boiler holding %.1f / %d L at %.1f C" ),
                                          liters, capacity, water_c ),
                           choices );
    if( chosen < 0 ) {
        return;
    }
    const int op = ops[chosen];
    if( !wood && op >= 0 && op <= 2 ) {
        boiler.set_var( "hvac_mode", op );
    } else if( op == 3 ) {
        int total = 0;
        for( const itype_id &kind : { clean_water_type, water_type } ) {
            const int n = std::min( empty - total, who.charges_of( kind ) );
            if( n > 0 && ccb::domains::character::use_charges_if_avail( who, kind, n ) ) {
                total += n;
                if( kind == water_type ) {
                    boiler.set_var( "hvac_clean", 0 );
                } else if( liters == 0 && total == n ) {
                    boiler.set_var( "hvac_clean", 1 );
                }
            }
        }
        const double added = total / static_cast<double>( per_liter );
        if( added > 0 ) {
            boiler.set_var( "hvac_water_l", liters + added );
            boiler.set_var( "hvac_water_c", ( water_c * liters + 15.0 * added ) / ( liters + added ) );
        }
    } else if( op == 4 ) {
        const int original = static_cast<int>( liters * per_liter + 0.0001 );
        item drawn( boiler.get_var( "hvac_clean", 0.0 ) == 1 ? clean_water_type : water_type,
                    calendar::now( wr ), original );
        ccb::domains::items::set_item_temperature( drawn, units::from_celsius( std::max( 1.0, water_c ) ) );
        if( liquid_handler::consume_liquid( who, drawn, 0 ) ) {
            boiler.set_var( "hvac_water_l", drawn.charges / static_cast<double>( per_liter ) );
            if( !wood && drawn.charges == 0 ) {
                boiler.set_var( "hvac_mode", 0 );
            }
        }
    }
}

void execute_hvac_menu_role( map &here, vehicle &target, const tripoint_abs_ms &pos,
                             int index, const std::string &role )
{
    ccb::sim::WorldRuntime *const wr =
        ccb::internal::vehicle_hvac::resolve_hvac_world( here, &target );
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    if( ccb::internal::vehicle_hvac::hvac_is_client( wr ) ) {
        who.add_msg_if_player( _( "Climate controls are only available to the host." ) );
        return;
    }
    item_location unit = target.part_base( index );
    if( !unit ) {
        return;
    }
    if( role == "HYDRONIC_BOILER" ) {
        operate_boiler( who, here, *unit );
    } else if( role == "DISCONNECT_HVAC" ) {
        const vpart_reference part( target, index );
        const bool split = part.part().info().has_flag( "SPLIT_HVAC_INDOOR" );
        const std::optional<vpart_reference> outdoor = split ?
                ccb::internal::vehicle_hvac::split_hvac_outdoor( here, part ) : std::nullopt;
        disconnect_hvac( who, *unit );
        if( split && !unit->has_var( "hvac_link" ) ) {
            ccb::internal::vehicle_hvac::clear_split_hvac_load( part, outdoor );
        }
    } else if( role == "SPLIT_HVAC_INDOOR" || role == "HYDRONIC_RADIATOR" ) {
        choose_hvac_link( who, here, here.get_bub( pos ), *unit, role == "HYDRONIC_RADIATOR" );
    } else if( role == "SPLIT_HVAC_POWER" ) {
        ccb::internal::vehicle_hvac::toggle_split_hvac( who, here, vpart_reference( target, index ) );
    } else {
        choose_thermostat( who, here, vpart_reference( target, index ), role == "CABIN_HVAC" );
    }
}

} // namespace

namespace ccb::internal::vehicle_hvac
{

void add_hvac_menu( veh_menu &menu, map &here, vehicle &target, const tripoint_abs_ms &pos )
{
    ccb::sim::WorldRuntime *const wr = resolve_hvac_world( here, &target );
    const bool is_client = hvac_is_client( wr );
    const auto add = [&]( const std::string & label, int index, const std::string & role,
    bool enabled = true ) {
        menu.add( label ).enable( enabled ).on_submit( [&here, &target, pos, index, role] {
            execute_hvac_menu_role( here, target, pos, index, role );
        } );
    };
    const auto add_link = [&]( const std::string & role, const std::string & connect,
    const std::string & disconnect ) {
        const int index = hvac_part_at( target, pos, role );
        if( index < 0 ) {
            return;
        }
        if( const item_location unit = target.part_base( index ) ) {
            const bool linked = unit->has_var( "hvac_link" );
            add( connect, index, role, !linked );
            if( linked ) {
                add( disconnect, index, "DISCONNECT_HVAC" );
            }
        }
    };
    if( const int index = hvac_part_at( target, pos, "SPLIT_HVAC_INDOOR" ); index >= 0 ) {
        add( split_hvac_power_action( target.part( index ) ), index, "SPLIT_HVAC_POWER" );
        add( _( "Set air conditioner mode and temperature" ), index, "SPLIT_HVAC_THERMOSTAT" );
    }
    add_link( "SPLIT_HVAC_INDOOR", _( "Connect the split air conditioner" ),
              _( "Disconnect the split air conditioner" ) );
    add_link( "HYDRONIC_RADIATOR", _( "Connect the radiator" ), _( "Disconnect the radiator" ) );
    if( const int index = hvac_part_at( target, pos, "HYDRONIC_BOILER" ); index >= 0 ) {
        const bool wood = target.part( index ).info().base_item == wood_boiler_id();
        add( wood ? _( "Manage boiler water" ) : _( "Operate water boiler" ), index, "HYDRONIC_BOILER" );
        if( target.is_appliance() && wood ) {
            menu.add( _( "Tend the boiler fire" ) ).on_submit( [&here, &target, pos] {
                const tripoint_bub_ms tile = here.get_bub( pos );
                ccb::sim::WorldRuntime *const w = resolve_hvac_world( here, &target );
                if( w != nullptr && has_wood_boiler( here, tile ) )
                {
                    iexamine::fireplace( w->player(), tile );
                }
            } );
        }
    }
    const bool at_cabin_controls =
        hvac_part_at( target, pos, "CONTROLS" ) >= 0 ||
        hvac_part_at( target, pos, "CTRL_ELECTRONIC" ) >= 0 ||
        hvac_part_at( target, pos, "CABIN_HVAC" ) >= 0;
    const bool at_cabin_window = hvac_part_at( target, pos, "CABIN_WINDOW" ) >= 0;
    if( at_cabin_controls ) {
        for( const vpart_reference &part : target.get_avail_parts( "CABIN_HVAC" ) ) {
            add( _( "Cabin climate control" ), part.part_index(), "CABIN_HVAC" );
            break;
        }
    }
    if( at_cabin_controls || at_cabin_window ) {
        std::vector<int> closed_windows;
        std::vector<int> open_windows;
        for( const vpart_reference &window : target.get_avail_parts( "CABIN_WINDOW" ) ) {
            ( window.part().open ? open_windows : closed_windows ).push_back( window.part_index() );
        }
        const auto add_windows = [&]( const std::string & label, std::vector<int> indices, bool opening ) {
            if( !indices.empty() ) {
                menu.add( label ).enable( !is_client )
                .on_submit( [&here, &target, indices = std::move( indices ), opening] {
                    ccb::sim::WorldRuntime *const w = resolve_hvac_world( here, &target );
                    if( w == nullptr )
                    {
                        return;
                    }
                    for( const int index : indices )
                    {
                        if( opening ) {
                            ccb::domains::vehicles::interaction::open( target, here, index );
                        } else if( ccb::domains::vehicles::interaction::can_close( target, index, w->player() ) ) {
                            ccb::domains::vehicles::interaction::close( target, here, index );
                        }
                    }
                } );
            }
        };
        add_windows( _( "Open cabin windows" ), std::move( closed_windows ), true );
        add_windows( _( "Close cabin windows" ), std::move( open_windows ), false );
    }
}

} // namespace ccb::internal::vehicle_hvac

std::optional<int> use_hvac_remote( Character *who, item *, const tripoint_bub_ms & )
{
    if( who == nullptr || who->is_npc() || who->world() == nullptr ||
        who->world()->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const wr = who->world();
    if( ccb::internal::vehicle_hvac::hvac_is_client( wr ) ) {
        return std::nullopt;
    }
    map &here = wr->current_map();
    const tripoint_bub_ms origin = who->pos_bub( here );
    std::vector<vpart_reference> units;
    std::vector<hvac_menu_choice> choices;
    for( const tripoint_bub_ms &p : here.points_in_radius(
             origin, ccb::internal::vehicle_hvac::hvac_link_range ) ) {
        if( !here.inbounds( p ) ) {
            continue;
        }
        const optional_vpart_position v = here.veh_at( p );
        const int index = v ? ccb::internal::vehicle_hvac::hvac_part_at(
                              v->vehicle(), here.get_abs( p ), "SPLIT_HVAC_INDOOR" ) : -1;
        if( index >= 0 && here.sees( origin, p, ccb::internal::vehicle_hvac::hvac_link_range, false ) ) {
            const int dist = square_dist( p.xy(), origin.xy() );
            choices.push_back( {
                std::to_string( units.size() ),
                string_format( _( "%s (%d tiles away)" ), v->vehicle().name, dist ),
                "", true, 0
            } );
            units.emplace_back( v->vehicle(), index );
        }
    }
    if( units.empty() ) {
        who->add_msg_if_player( _( "No indoor unit is in range." ) );
        return std::nullopt;
    }
    const int chosen = prompt_select_index(
                           wr, "vehicle_hvac::remote_unit",
                           _( "Select an indoor air conditioner" ), choices );
    if( chosen < 0 ) {
        return std::nullopt;
    }
    choose_thermostat( *who, here, units[chosen], false );
    return 0;
}
