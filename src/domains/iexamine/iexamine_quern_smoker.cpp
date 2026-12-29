#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <cstdio>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_thermal_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_coal_lump( "coal_lump" );

using ccb::internal::iexamine_split::pick_firestarter_and_fire;
using ccb::internal::iexamine_split::submit_smoking_rack_choice;

static std::optional<comp_selection<item_comp>> choose_mill_input(
            Character &who, map &here, units::volume remaining )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const auto filter = [&]( const item & entry ) {
        return mill::accepts( entry ) && entry.is_owned_by( who, true ) &&
               !craft_reservation::contains_reserved( who.world(), entry );
    };
    temp_crafting_inventory combined = who.crafting_inventory();
    combined.remove_items_with( [&]( const item & entry ) {
        return !filter( entry );
    } );

    const std::string menu_title = _( "Load mill with what kind of product?" );
    std::vector<item_comp> choices;
    std::vector<std::string> choice_labels;
    std::set<itype_id> listed;
    for( const item *entry : combined.items_with( []( const item & ) {
    return true;
} ) ) {
        const itype_id &type = entry->typeId();
        if( !listed.insert( type ).second ) {
            continue;
        }
        const int available = entry->count_by_charges() ? combined.charges_of( type ) :
                              combined.amount_of( type );
        const units::volume unit_volume = ccb::domains::items::base_volume( *( entry ) );
        const int fitting = unit_volume > 0_ml ? std::min<int>( available, remaining / unit_volume ) :
                            available;
        choice_labels.push_back( string_format( "%d %s", available, item::nname( type, available ) ) );
        choices.emplace_back( type, fitting );
    }
    if( choices.empty() ) {
        who.add_msg_if_player( _( "You don't have any products that can be milled." ) );
        return std::nullopt;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( choices.size() );
    for( size_t i = 0; i < choices.size(); ++i ) {
        options.push_back( {
            choices[i].type.str(),
            choice_labels[i],
            choices[i].count > 0
        } );
    }
    const int menu_ret = ccb::internal::iexamine_split::query_menu_index(
                             who.world(), "iexamine::mill_input", menu_title, std::move( options ), true );
    if( !lifetime || !context || who.pos_abs() != origin ||
        menu_ret < 0 || static_cast<size_t>( menu_ret ) >= choices.size() ) {
        return std::nullopt;
    }
    item_comp choice = choices[menu_ret];
    int amount = choice.count;
    const std::string qty_prompt = string_format( _( "Insert how many %s into the mill?" ),
                                   item::nname( choice.type, choice.count ) );
    const ccb::protocol::ChoiceAnswer *const got_amount = ccb::sim::ChoiceSession::query_active(
                who.world(), ccb::protocol::ChoiceSpec::integer_input(
                    "iexamine::mill_amount", qty_prompt, true, amount ) );
    if( got_amount == nullptr || got_amount->cancelled || !got_amount->int_value ||
        !lifetime || !context || who.pos_abs() != origin || *got_amount->int_value <= 0 ) {
        return std::nullopt;
    }
    amount = *got_amount->int_value;
    if( amount > choice.count ) {
        who.add_msg_if_player( m_info, _( "You can't place that many." ) );
        return std::nullopt;
    }
    choice.count = amount;
    temp_crafting_inventory nearby;
    nearby.form_from_map( who.pos_bub( here ), pickup_range, &who );
    const auto selected = ccb::domains::character::select_item_component( who,  { choice }, 1, nearby,
                          true, filter );
    if( selected.use_from == usage_from::cancel || !lifetime || !context || who.pos_abs() != origin ) {
        return std::nullopt;
    }
    return selected;
}

void iexamine::quern_examine( Character &who, const tripoint_bub_ms &tile )
{
    map &here = target_map( who );
    if( !mill::can_operate( who, here, tile ) ) {
        return;
    }
    mill::command choice = mill::inspect( who, here, tile );
    const auto dispatch = [&]() {
        if( !( who.world() != nullptr && &who == &who.world()->player() &&
               who.world()->mp_hooks() != nullptr ) ||
            !who.world()->mp_hooks()->client_mill_command( *who.world(), choice ) ) {
            mill::execute( who, here, choice );
        }
    };
    if( mill::needs_recovery( here, tile ) ) {
        choice.action = mill::operation::recover;
        dispatch();
        return;
    }

    const bool active = mill::is_active( here, tile );
    time_duration time_left = 0_turns;
    units::volume occupied = 0_ml;
    for( const item &entry : here.i_at( tile ) ) {
        if( entry.typeId() == mill::clock_type ) {
            time_left = time_duration::from_turns( entry.item_counter );
        } else {
            occupied += entry.volume();
        }
    }
    const bool empty = choice.contents.empty();
    const units::volume remaining = mill::capacity - occupied;

    const std::string menu_title = _( "What to do with the mill?" );
    struct quern_entry {
        int retval = 0;
        bool enabled = true;
        int hotkey = -1;
        std::string id;
        std::string label;
        std::string desc;
    };
    std::vector<quern_entry> entries;
    entries.push_back( { 0, true, 'i', "inspect", _( "Inspect mill" ), "" } );
    if( active ) {
        entries.push_back( {
            4, true, 'x', "stop", _( "Apply brake to mill" ),
            _( "Applying the brake will stop milling process." )
        } );
    } else {
        entries.push_back( {
            1, !empty, 'r', "start", _( "Remove brake and start milling" ),
            string_format( _( "Remove brake and start milling, milling will take about %s." ),
                           to_string( who.world(), mill::duration ) )
        } );
        entries.push_back( {
            2, remaining > 0_ml, 'p', "load",
            remaining <= 0_ml ? _( "Insert products for milling… mill is full" ) :
            string_format( _( "Insert products for milling… remaining capacity is %s %s" ),
                           format_volume( remaining ), volume_units_abbr() ),
            _( "Fill the mill with starchy products such as wheat, barley or oats." )
        } );
        entries.push_back( { 3, !empty, 'e', "unload", _( "Remove products from mill" ), "" } );
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const quern_entry &entry : entries ) {
        options.push_back( { entry.id, entry.label, entry.enabled, entry.desc } );
    }
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   who.world(), "iexamine::quern", menu_title, std::move( options ), true );
    if( !lifetime || !context || who.pos_abs() != choice.origin ) {
        return;
    }
    if( chosen == "inspect" ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
        std::string details = colorize( active ? _( "There's a mill here.  It is turning and milling." ) :
                                        _( "There's a mill here." ), c_green ) + "\n";
        if( active && time_left > 0_turns ) {
            details += string_format( _( "It should take about %s to finish milling." ),
                                      to_string_clipped( who.world(), time_left ) ) + "\n";
        }
        details += colorize( _( "You inspect its contents and find: " ), c_green ) + "\n\n";
        const map_stack contents = here.i_at( tile );
        if( contents.empty() ) {
            details += _( "…that it is empty." );
        }
        for( const item &entry : contents ) {
            if( entry.typeId() != mill::clock_type ) {
                details += "-> " + entry.display_name() + "\n";
            }
        }
        ccb::sim::messages::push( who.world(), m_info, "%s", details );
        return;
    } else if( chosen == "start" ) {
        choice.action = mill::operation::start;
    } else if( chosen == "load" ) {
        choice.action = mill::operation::load;
        choice.input = choose_mill_input( who, here, remaining );
        if( !choice.input ) {
            return;
        }
    } else if( chosen == "unload" ) {
        choice.action = mill::operation::unload;
    } else if( chosen == "stop" ) {
        choice.action = mill::operation::stop;
    } else {
        return;
    }
    dispatch();
}

namespace
{

std::vector<ccb::protocol::ChoiceOption> build_smoker_menu_options(
    const ccb::sim::WorldRuntime *world, const furn_id &f,
    const bool active, const bool portable, const bool grain_dryer,
    const bool empty, const bool full,
    const bool f_check, const bool has_coal, const bool has_enough_coal,
    const bool has_coal_in_inventory, const int coal_charges, const int need_charges,
    const int max_charges, const units::volume remaining_capacity )
{
    std::vector<ccb::protocol::ChoiceOption> options;
    options.push_back( { "inspect",
                         grain_dryer ? _( "Inspect grain dryer" ) : _( "Inspect smoking rack" ),
                         true } );

    if( !active ) {
        const std::string light_label =
            empty ? ( grain_dryer ?
                      _( "Light up and dry food… insert some food for drying first" ) :
                      _( "Light up and smoke food… insert some food for smoking first" ) ) :
            !has_enough_coal ? string_format(
                grain_dryer ?
                _( "Light up and dry food… need extra %d charges of charcoal or coal" ) :
                _( "Light up and smoke food… need extra %d charges of charcoal" ),
                need_charges - coal_charges ) :
            ( grain_dryer ? _( "Light up and dry food" ) : _( "Light up and smoke food" ) );
        const std::string light_desc = grain_dryer ?
                                       string_format(
                                           _( "Light up the grain dryer and start drying.  Drying will take about %s." ),
                                           to_string_approx( world, time_duration::from_turns(
                                                   smoking_rack::cycle_duration_turns( f ) ) ) ) :
                                       _( "Light up the smoking rack and start smoking.  Smoking will take about 6 hours." );
        options.push_back( { "light", light_label, !empty &&has_enough_coal, light_desc } );

        const std::string load_label =
            full ? ( grain_dryer ?
                     _( "Insert food for drying… grain dryer is full" ) :
                     _( "Insert food for smoking… smoking rack is full" ) ) :
            string_format( grain_dryer ?
                           _( "Insert food for drying… remaining capacity is %s %s" ) :
                           _( "Insert food for smoking… remaining capacity is %s %s" ),
                           format_volume( remaining_capacity ), volume_units_abbr() );
        const std::string load_desc = grain_dryer ?
                                      _( "Fill the grain dryer with dehydratable food such as grain, fruit, vegetables, or raw meat." ) :
                                      _( "Fill the smoking rack with raw meat, fish or sausages for smoking or fruit or vegetable or smoked meat for drying." );
        options.push_back( { "load_food", load_label, !full, load_desc } );

        if( portable ) {
            options.push_back( { "disassemble", _( "Disassemble the smoking rack" ), true } );
        }
        if( f_check ) {
            options.push_back( { "remove_food",
                                 grain_dryer ? _( "Remove food from grain dryer" ) : _( "Remove food from smoking rack" ),
                                 true } );
        }
        const std::string fuel_label =
            !has_coal_in_inventory ?
            ( grain_dryer ? _( "Reload with charcoal or coal… you don't have any" ) :
              _( "Reload with charcoal… you don't have any" ) ) :
            ( coal_charges >= max_charges ?
              ( grain_dryer ? _( "Reload with charcoal or coal… at maximum capacity" ) :
                _( "Reload with charcoal… at maximum capacity" ) ) :
              ( grain_dryer ? _( "Reload with charcoal or coal" ) : _( "Reload with charcoal" ) ) );
        const std::string fuel_desc = grain_dryer ?
                                      string_format(
                                          _( "Minimal amount of charcoal or coal is %d charges; larger batches require more fuel." ),
                                          smoking_rack::fuel_required( f, 0_ml ) ) :
                                      string_format(
                                          _( "You need %d charges of charcoal for %s %s of food.  Minimal amount of charcoal is %d charges." ),
                                          smoking_rack::fuel_per_liter, format_volume( 1_liter ),
                                          volume_units_long(), smoking_rack::minimum_fuel );
        options.push_back( {
            "load_fuel", fuel_label, has_coal_in_inventory &&coal_charges < max_charges,
            fuel_desc
        } );
    } else {
        const std::string quench_desc = grain_dryer ?
                                        _( "Quenching will stop the drying process, but also destroy all used fuel." ) :
                                        _( "Quenching will stop smoking process, but also destroy all used charcoal." );
        options.push_back( { "quench",
                             grain_dryer ? _( "Quench burning fuel" ) : _( "Quench burning charcoal" ),
                             true, quench_desc } );
    }

    if( has_coal ) {
        const std::string remove_label = active ?
                                         string_format( grain_dryer ?
                                                 _( "Rake out %d excess charges of fuel from grain dryer" ) :
                                                 _( "Rake out %d excess charges of charcoal from smoking rack" ),
                                                 coal_charges ) :
                                         string_format( grain_dryer ?
                                                 _( "Remove %d charges of fuel from grain dryer" ) :
                                                 _( "Remove %d charges of charcoal from smoking rack" ),
                                                 coal_charges );
        options.push_back( {
            "remove_fuel",
            remove_label,
            true
        } );
    }
    return options;
}

void inspect_smoking_rack_popup( ccb::sim::WorldRuntime *rt, const bool active,
                                 const bool grain_dryer,
                                 const time_duration time_left,
                                 const int hours_left, const int minutes_left,
                                 const map_stack &items_here )
{
    std::string pop;
    if( active ) {
        pop += colorize( grain_dryer ?
                         _( "There's a grain dryer here.  It is lit and drying." ) :
                         _( "There's a smoking rack here.  It is lit and smoking." ), c_green ) + "\n";
        if( time_left > 0_turns ) {
            if( minutes_left > 60 ) {
                pop += string_format( grain_dryer ?
                                      n_gettext( "It will finish drying in about %d hour.",
                                                 "It will finish drying in about %d hours.",
                                                 hours_left ) :
                                      n_gettext( "It will finish smoking in about %d hour.",
                                                 "It will finish smoking in about %d hours.",
                                                 hours_left ), hours_left ) + "\n\n";
            } else if( minutes_left > 30 ) {
                pop += ( grain_dryer ?
                         _( "It will finish drying in less than an hour." ) :
                         _( "It will finish smoking in less than an hour." ) ) + std::string( "\n" );
            } else {
                pop += string_format( grain_dryer ?
                                      n_gettext( "It should take about %d minute to finish drying.",
                                                 "It should take about %d minutes to finish drying.",
                                                 minutes_left ) :
                                      n_gettext( "It should take about %d minute to finish smoking.",
                                                 "It should take about %d minutes to finish smoking.",
                                                 minutes_left ), minutes_left ) + "\n ";
            }
        }
    } else {
        pop += colorize( grain_dryer ?
                         _( "There's a grain dryer here." ) :
                         _( "There's a smoking rack here." ), c_green ) + "\n";
    }
    pop += colorize( _( "You inspect its contents and find: " ), c_green ) + "\n";
    if( items_here.empty() ) {
        pop += _( "…that it is empty." );
    } else {
        for( const item &it : items_here ) {
            if( smoking_rack::is_embers( it ) ) {
                pop += "\n" + colorize( _( "You see some smoldering embers there." ), c_red ) + "\n";
                continue;
            }
            pop += "-> " + it.display_name() + "\n";
        }
    }
    ccb::sim::messages::push( rt, m_info, "%s", pop );
}

void smoker_load_fuel_prompt( Character &you, map &here, const furn_id &f,
                              const smoking_rack::command &observed,
                              const int coal_charges, const int max_charges,
                              const std::function<bool()> &still_at_rack )
{
    const itype *type = f->crafting_pseudo_item_type();
    if( !type ) {
        return;
    }
    item pseudo( type );
    item_location target( map_cursor( here, observed.target.position ), &pseudo );
    const item::reload_option selected = ccb::internal::iexamine_split::query_select_ammo(
            you, target, "iexamine::smoker_charcoal_ammo" );
    if( !still_at_rack() || !selected ||
        !smoking_rack::accepts_fuel( f, selected.ammo->typeId() ) ) {
        return;
    }
    const int maximum = std::min( selected.qty(), max_charges - coal_charges );
    int quantity = maximum;
    const item_source source = capture_item_source( you, selected.ammo );
    if( maximum > 0 ) {
        const std::string qty_prompt = string_format(
                                           _( "Put how many of the %s into the %s?" ),
                                           selected.ammo->typeId()->nname( maximum ), f->name() );
        const ccb::protocol::ChoiceAnswer *const got_qty = ccb::sim::ChoiceSession::query_active(
                    you.world(), ccb::protocol::ChoiceSpec::integer_input(
                        "iexamine::smoker_charcoal_qty", qty_prompt, true, quantity ) );
        if( got_qty != nullptr && !got_qty->cancelled && got_qty->int_value &&
            still_at_rack() && *got_qty->int_value > 0 && *got_qty->int_value <= maximum ) {
            auto command = observed;
            command.action = smoking_rack::operation::load_fuel;
            command.items.push_back( { source, *got_qty->int_value } );
            submit_smoking_rack_choice( you, here, command );
        }
    }
}

void smoker_load_food_prompt( Character &you, map &here,
                              const smoking_rack::command &observed,
                              const bool grain_dryer,
                              const std::function<bool()> &still_at_rack )
{
    const drop_locations selected = ccb::internal::iexamine_split::query_nearby_or_inv_items_multi(
                                        you, here, "iexamine::smoker_load_food",
                                        grain_dryer ? _( "Select food to dry" ) :
                                        _( "Select food to smoke" ),
                                        pickup_range,
                                        grain_dryer ? _( "You have no food to dry." ) :
                                        _( "You have no food to smoke." ),
    []( const item_location & cand ) {
        return ccb::domains::items::is_smokable( *cand );
    } );
    if( !still_at_rack() ) {
        return;
    }
    auto command = observed;
    command.action = smoking_rack::operation::load_food;
    for( const auto &selection : selected ) {
        if( selection.first ) {
            command.items.push_back( {
                capture_item_source( you, selection.first ),
                selection.second
            } );
        }
    }
    if( !command.items.empty() ) {
        submit_smoking_rack_choice( you, here, command );
    }
}

} // namespace

void iexamine::smoker_options( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    using smoking_rack::operation;
    const bool remote = you.world() != nullptr && &you == &you.world()->player() &&
                        you.world()->mp_hooks() != nullptr &&
                        you.world()->mp_hooks()->is_client_mode( *you.world() );
    if( smoking_rack::needs_recovery( here, examp ) ) {
        if( remote ) {
            submit_smoking_rack_choice( you, here, smoking_rack::capture( you, here, examp,
                                        operation::recover ) );
            return;
        }
        smoking_rack::reconcile( here, examp );
    }
    const furn_id f = here.furn( examp );
    const bool active = smoking_rack::is_active( f );
    const bool portable = smoking_rack::is_portable( f );
    const bool grain_dryer = smoking_rack::is_grain_dryer( f );
    if( !active && !smoking_rack::is_idle( f ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto observed = smoking_rack::capture( you, here, examp, operation::recover );
    const auto still_at_rack = [&]() {
        return lifetime && context && you.pos_abs() == observed.origin &&
               observed.target.matches( here ) &&
               smoking_rack::capture( you, here, examp, operation::recover ).batch == observed.batch;
    };
    const auto submit = [&]( operation action ) {
        if( still_at_rack() ) {
            submit_smoking_rack_choice( you, here, smoking_rack::capture( you, here, examp, action ) );
        }
    };
    const map_stack items_here = here.i_at( examp );

    time_duration time_left = 0_turns;
    int hours_left = 0;
    int minutes_left = 0;
    units::volume f_volume = 0_ml;
    bool f_check = false;

    for( const item &it : items_here ) {
        if( it.is_food() ) {
            f_check = true;
            f_volume += it.volume();
        }
        if( active && smoking_rack::is_embers( it ) ) {
            time_left = time_duration::from_turns( it.item_counter );
            hours_left = to_hours<int>( time_left );
            minutes_left = to_minutes<int>( time_left ) + 1;
        }
    }

    const units::volume capacity = smoking_rack::food_capacity( f );
    const units::volume remaining_capacity = capacity - f_volume;
    const bool has_coal_in_inventory = you.crafting_inventory().charges_of( itype_charcoal ) > 0 ||
                                       ( smoking_rack::accepts_fuel( f, itype_coal_lump ) &&
                                         you.crafting_inventory().charges_of( itype_coal_lump ) > 0 );
    int coal_charges = 0;
    for( const item &it : items_here ) {
        if( smoking_rack::accepts_fuel( f, it.typeId() ) ) {
            coal_charges += std::max( it.charges, 0 );
        }
    }
    const int need_charges = smoking_rack::fuel_required( f, f_volume );
    const int max_charges = smoking_rack::fuel_capacity( f );

    std::vector<ccb::protocol::ChoiceOption> options =
        build_smoker_menu_options( you.world(), f, active, portable, grain_dryer,
                                   f_volume == 0_ml, remaining_capacity <= 0_ml,
                                   f_check, coal_charges > 0, coal_charges >= need_charges,
                                   has_coal_in_inventory, coal_charges, need_charges, max_charges,
                                   remaining_capacity );
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   you.world(), "iexamine::smoker",
                                   grain_dryer ?
                                   _( "What to do with the grain dryer:" ) :
                                   _( "What to do with the smoking rack:" ),
                                   std::move( options ), true );
    if( !still_at_rack() ) {
        return;
    }

    if( chosen == "inspect" ) {
        inspect_smoking_rack_popup( you.world(), active, grain_dryer, time_left, hours_left,
                                    minutes_left, items_here );
    } else if( chosen == "light" ) {
        if( !active && ( remote || smoking_rack::prepare( you, here, examp, true ) ==
                         smoking_rack::preparation::ready ) ) {
            pick_firestarter_and_fire( you, examp, firestarter_actor::start_type::SMOKER );
        }
    } else if( chosen == "load_food" ) {
        smoker_load_food_prompt( you, here, observed, grain_dryer, still_at_rack );
    } else if( chosen == "load_fuel" ) {
        smoker_load_fuel_prompt( you, here, f, observed, coal_charges, max_charges, still_at_rack );
    } else if( chosen == "remove_food" ) {
        submit( operation::remove_food );
    } else if( chosen == "remove_fuel" ) {
        submit( operation::remove_fuel );
    } else if( chosen == "quench" ) {
        submit( operation::quench );
    } else if( chosen == "disassemble" ) {
        deployed_furniture( you, examp );
    } else {
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( you.world() );
        if( session == nullptr || !session->has_pending_choice() ) {
            ccb::sim::messages::push( you.world(), m_info, "%s", _( "Never mind." ) );
        }
    }
}
