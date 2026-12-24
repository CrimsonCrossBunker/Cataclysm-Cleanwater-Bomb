#include "domains/crafting/smoking_rack.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/systems/output_text.h"
#include "domains/systems/units_utility.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace smoking_rack
{
namespace
{
const itype_id smoke_plume( "fake_smoke_plume" );
const itype_id charcoal( "charcoal" );
const itype_id coal_lump( "coal_lump" );
const bionic_id lighter( "bio_lighter" );
constexpr time_duration smoke_duration = 6_hours;
constexpr size_t max_portions = 4096;

struct rack_spec {
    furn_str_id idle;
    furn_str_id active;
    units::volume capacity;
    time_duration duration;
    bool portable;
    bool accepts_coal;
    bool grain_dryer;
    int fuel_per_liter_val;
    int min_fuel_val;
};

const std::array<rack_spec, 4> &specs()
{
    static const std::array<rack_spec, 4> table = {{
            {
                furn_str_id( "f_smoking_rack" ), furn_str_id( "f_smoking_rack_active" ),
                20_liter, 6_hours, false, false, false, fuel_per_liter, minimum_fuel
            },
            {
                furn_str_id( "f_metal_smoking_rack" ), furn_str_id( "f_metal_smoking_rack_active" ),
                15_liter, 6_hours, true, false, false, fuel_per_liter, minimum_fuel
            },
            {
                furn_str_id( "f_grain_dryer" ), furn_str_id( "f_grain_dryer_active" ),
                1000_liter, 6_hours, false, true, true, 60, 600
            },
            {
                furn_str_id( "f_industrial_grain_dryer" ), furn_str_id( "f_industrial_grain_dryer_active" ),
                3000_liter, 3_hours, false, true, true, 30, 600
            },
        }
    };
    return table;
}

const rack_spec *find_spec( const furn_id &furniture )
{
    for( const rack_spec &spec : specs() ) {
        if( furniture == spec.idle || furniture == spec.active ) {
            return &spec;
        }
    }
    return nullptr;
}

const rack_spec &spec_or_default( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return spec != nullptr ? *spec : specs()[0];
}

int count_loaded_fuel( const furn_id &rack, const map_stack &items )
{
    int total = 0;
    for( const item &it : items ) {
        if( accepts_fuel( rack, it.typeId() ) ) {
            total += std::max( it.charges, 0 );
        }
    }
    return total;
}

int fuel_required_for_spec( const rack_spec &spec, units::volume food )
{
    const std::int64_t required = static_cast<std::int64_t>( to_liter( food ) ) *
                                  spec.fuel_per_liter_val;
    return static_cast<int>( std::max<std::int64_t>( required, spec.min_fuel_val ) );
}

int64_t live_batch( const map_stack &items )
{
    for( const item &it : items ) {
        if( is_embers( it ) && it.active ) {
            return it.uid().get_value();
        }
    }
    return 0;
}

bool stop( map &here, const tripoint_bub_ms &pos )
{
    const furn_id rack = here.furn( pos );
    const rack_spec *spec = find_spec( rack );
    if( spec == nullptr || rack != spec->active ||
        here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) {
        return false;
    }
    if( !here.furn_set( pos, spec->idle ) ) {
        return false;
    }
    map_stack items = here.i_at( pos );
    for( auto it = items.begin(); it != items.end(); ) {
        if( is_embers( *it ) ) {
            it = items.erase( it );
        } else {
            it->unset_flag( flag_PROCESSING );
            ++it;
        }
    }
    return true;
}

bool removable( const item &it, operation action, const furn_id &rack )
{
    return action == operation::remove_food ? it.is_food() : accepts_fuel( rack, it.typeId() );
}

bool available_to_load( Character &who, map &here, const item_location &source,
                        const tripoint_abs_ms &target )
{
    if( !source || !source->is_owned_by( who, true ) ) {
        return false;
    }
    if( source.held_by( who ) ) {
        return who.can_drop( *source ).success() &&
               ( !who.is_worn( *source ) || who.can_takeoff( *source ).success() );
    }
    const tripoint_bub_ms pos = source.pos_bub( here );
    const tripoint_bub_ms origin = who.pos_bub( here );
    return source.pos_abs() != target && pos.z() == origin.z() && here.inbounds( pos ) &&
           ccb::domains::maps::accessible_items( here,  pos ) &&
           ( pos == origin || here.clear_path( origin, pos, pickup_range, 1, 100 ) );
}

item_location resolve_move_source( Character &who, map &here, const tripoint_bub_ms &pos,
                                   const furn_id &rack, const command &request,
                                   const portion &selected, bool loading, bool loading_food )
{
    if( !loading ) {
        // A rack is sealed to the ordinary item selectors. Resolve only
        // top-level items on this exact rack, never arbitrary sources.
        if( selected.source.kind != "map" || selected.source.position != request.target.position ||
            selected.source.path.size() != 1 ) {
            return {};
        }
        item_location source;
        for( item &it : here.i_at( pos ) ) {
            if( it.uid().get_value() != selected.source.path.front() ) {
                continue;
            }
            if( source ) {
                return {};
            }
            source = item_location( map_cursor( here, request.target.position ), &it );
        }
        if( !source || source->count() != selected.quantity ||
            !removable( *source, request.action, rack ) ) {
            return {};
        }
        return source;
    }

    if( selected.source.kind != "carried" && selected.source.kind != "map" &&
        selected.source.kind != "vehicle" ) {
        return {};
    }
    item_location source = resolve_item_source( who, here, selected.source, pickup_range );
    if( !available_to_load( who, here, source, request.target.position ) ||
        source->count() < selected.quantity ) {
        return {};
    }
    if( loading_food && ( !ccb::domains::items::is_smokable( *source ) ||
                          ccb::domains::items::rotten( *source ) ) ) {
        return {};
    }
    if( !loading_food && !accepts_fuel( rack, source->typeId() ) ) {
        return {};
    }
    return source;
}

bool apply_load_portion( Character &who, map &here, const tripoint_bub_ms &pos,
                         const character_action_guard &lifetime,
                         const safe_reference<map> &context,
                         item_location &source, const portion &selected, bool loading_food,
                         units::volume &remaining_food, int &remaining_fuel,
                         std::vector<tripoint_abs_ms> *changed_tiles, bool &changed,
                         bool &keep_going )
{
    item moved( *source );
    const tripoint_abs_ms source_pos = source.pos_abs();
    if( moved.count_by_charges() ) {
        const int fits = loading_food ?
                         ccb::domains::items::charges_per_volume( moved, std::max( remaining_food, 0_ml ) ) :
                         remaining_fuel;
        moved.charges = std::min( selected.quantity, fits );
    }
    const int quantity = moved.count();
    const units::volume volume = moved.volume();
    if( quantity <= 0 || ( loading_food && volume > remaining_food ) ) {
        who.add_msg_if_player( m_info, _( "The %s doesn't fit in the rack." ), moved.tname() );
        return false;
    }
    const int cost = ccb::domains::character::item_handling_cost( who, moved );
    const std::string name = moved.tname( quantity );
    // Stage in the sealed rack before debiting the original. Food is
    // checked for rot again when the rack actually starts smoking.
    item &placed = ccb::domains::maps::add_item_unprocessed( here, pos, std::move( moved ) );
    if( placed.is_null() ) {
        return false;
    }
    if( source->count_by_charges() && source->charges > quantity ) {
        source->charges -= quantity;
        source.on_contents_changed();
    } else {
        source.remove_item();
    }
    changed = true;
    if( changed_tiles ) {
        changed_tiles->push_back( source_pos );
    }
    if( !lifetime || !context ) {
        keep_going = false;
        return true;
    }
    if( loading_food ) {
        remaining_food -= volume;
    } else {
        remaining_fuel -= quantity;
    }
    who.mod_moves( -cost );
    who.add_msg_if_player( m_info, _( "You carefully place %1$d %2$s in the rack." ), quantity,
                           name );
    return true;
}

bool apply_unload_portion( Character &who, map &here, const tripoint_abs_ms &destination,
                           const character_action_guard &lifetime,
                           const safe_reference<map> &context,
                           item_location &source,
                           std::vector<tripoint_abs_ms> *changed_tiles, bool &changed,
                           bool &keep_going )
{
    const int cost = ccb::domains::character::item_handling_cost( who, *source );
    const std::string name = source->tname();
    item_location placed;
    if( ccb::domains::maps::unload_furniture_item( here, source, who, &placed ) == 0 ) {
        return false;
    }
    changed = true;
    if( changed_tiles ) {
        changed_tiles->push_back( destination );
        if( placed && placed.pos_abs() != destination ) {
            changed_tiles->push_back( placed.pos_abs() );
        }
    }
    if( !lifetime || !context ) {
        keep_going = false;
        return true;
    }
    who.mod_moves( -cost );
    who.add_msg_if_player( _( "You remove %s from the rack." ), name );
    return true;
}

bool move_portions( Character &who, map &here, const tripoint_bub_ms &pos,
                    const command &request, std::vector<tripoint_abs_ms> *changed_tiles )
{
    const bool loading_food = request.action == operation::load_food;
    const bool loading_fuel = request.action == operation::load_fuel;
    const bool loading = loading_food || loading_fuel;
    const tripoint_abs_ms destination = who.pos_abs();
    const furn_id rack = here.furn( pos );
    if( is_active( rack ) && request.action != operation::remove_fuel ) {
        return false;
    }
    units::volume remaining_food = 0_ml;
    int remaining_fuel = 0;
    if( loading_food ) {
        remaining_food = food_capacity( rack );
        for( const item &it : here.i_at( pos ) ) {
            if( it.is_food() ) {
                remaining_food -= it.volume();
            }
        }
    } else if( loading_fuel ) {
        remaining_fuel = fuel_capacity( rack ) - count_loaded_fuel( rack, here.i_at( pos ) );
    }

    const auto context = here.get_context_reference();
    const character_action_guard lifetime( who );
    std::set<int64_t> handled;
    bool changed = false;
    bool keep_going = true;
    for( const portion &selected : request.items ) {
        if( !keep_going || !lifetime || !context || who.pos_abs() != destination ||
            !request.target.matches( here ) ||
            ( is_active( rack ) && live_batch( here.i_at( pos ) ) != request.batch ) ) {
            break;
        }
        if( selected.quantity <= 0 || selected.source.path.empty() ||
            !handled.insert( selected.source.path.back() ).second ) {
            continue;
        }
        item_location source = resolve_move_source( who, here, pos, rack, request, selected,
                               loading, loading_food );
        if( !source ) {
            continue;
        }
        if( loading ) {
            apply_load_portion( who, here, pos, lifetime, context, source, selected, loading_food,
                                remaining_food, remaining_fuel, changed_tiles, changed,
                                keep_going );
        } else {
            apply_unload_portion( who, here, destination, lifetime, context, source, changed_tiles,
                                  changed, keep_going );
        }
    }
    if( changed && lifetime ) {
        who.invalidate_crafting_inventory();
    }
    return changed;
}
} // namespace

bool is_idle( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return spec != nullptr && furniture == spec->idle;
}

bool is_active( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return spec != nullptr && furniture == spec->active;
}

bool is_portable( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return spec != nullptr && spec->portable;
}

bool is_grain_dryer( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return spec != nullptr && spec->grain_dryer;
}

bool is_embers( const item &it )
{
    return it.typeId() == smoke_plume;
}

bool accepts_fuel( const furn_id &furniture, const itype_id &fuel )
{
    const rack_spec *spec = find_spec( furniture );
    if( spec == nullptr ) {
        return false;
    }
    return fuel == charcoal || ( spec->accepts_coal && fuel == coal_lump );
}

int cycle_duration_turns( const furn_id &furniture )
{
    const rack_spec *spec = find_spec( furniture );
    return to_turns<int>( spec != nullptr ? spec->duration : smoke_duration );
}

units::volume food_capacity( const furn_id &furniture )
{
    return spec_or_default( furniture ).capacity;
}

int fuel_capacity( const furn_id &furniture )
{
    const itype *pseudo = furniture->crafting_pseudo_item_type();
    if( !pseudo ) {
        return 0;
    }
    const item pseudo_item( pseudo );
    int cap = 0;
    for( const itype_id &fuel_id : {
             charcoal, coal_lump
         } ) {
        if( !accepts_fuel( furniture, fuel_id ) ) {
            continue;
        }
        const itype *fuel = item::find_type( fuel_id );
        if( fuel && fuel->ammo ) {
            cap = std::max( cap, ccb::domains::items::ammo_capacity( pseudo_item, fuel->ammo->type,
                            false, nullptr ) );
        }
    }
    return cap;
}

int fuel_required( units::volume food )
{
    return fuel_required_for_spec( specs()[0], food );
}

int fuel_required( const furn_id &furniture, units::volume food )
{
    return fuel_required_for_spec( spec_or_default( furniture ), food );
}

preparation prepare( Character &who, map &here, const tripoint_bub_ms &pos, bool eject_invalid )
{
    const furn_id rack = here.furn( pos );
    if( !here.inbounds( pos ) || !is_idle( rack ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) {
        return preparation::unready;
    }
    const rack_spec &spec = spec_or_default( rack );
    const units::volume capacity = spec.capacity;
    units::volume food = 0_ml;
    int fuel = 0;
    for( item &it : here.i_at( pos ) ) {
        if( accepts_fuel( rack, it.typeId() ) ) {
            fuel += std::max( it.charges, 0 );
        } else if( ccb::domains::items::is_smokable( it ) ) {
            food += it.volume();
            if( eject_invalid && it.has_flag( flag_SMOKED ) ) {
                who.add_msg_if_player(
                    spec.grain_dryer ?
                    _( "This dryer has some dried food that might be ruined by processing it again." ) :
                    _( "This rack has some smoked food that might be dehydrated by smoking it again." ) );
            }
        } else if( it.has_flag( flag_SMOKED ) ) {
            if( spec.grain_dryer ) {
                who.add_msg_if_player( _( "This grain dryer already contains dried food." ) );
                who.add_msg_if_player( _( "Remove it before firing the grain dryer again." ) );
            } else {
                who.add_msg_if_player( _( "This rack already contains smoked food." ) );
                who.add_msg_if_player( _( "Remove it before firing the smoking rack again." ) );
            }
            return preparation::unready;
        } else {
            const std::string name = it.tname( 1, false );
            who.add_msg_if_player( m_bad,
                                   spec.grain_dryer ?
                                   _( "This dryer contains %s, which can't be dried!" ) :
                                   _( "This rack contains %s, which can't be smoked!" ), name );
            if( !eject_invalid ) {
                return preparation::unready;
            }
            const int cost = ccb::domains::character::item_handling_cost( who,  it );
            const character_action_guard lifetime( who );
            item_location source( map_cursor( here, here.get_abs( pos ) ), &it );
            if( ccb::domains::maps::unload_furniture_item( here,  source, who ) == 0 ) {
                return preparation::unready;
            }
            if( lifetime ) {
                who.add_msg_if_player( spec.grain_dryer ?
                                       _( "You remove %s from the grain dryer." ) :
                                       _( "You remove %s from the rack." ), name );
                who.mod_moves( -cost );
            }
            return preparation::ejected;
        }
    }
    const int needed = fuel_required( rack, food );
    if( food == 0_ml ) {
        who.add_msg_if_player(
            spec.grain_dryer ?
            _( "This grain dryer is empty.  Fill it with grain or food to dry and try again." ) :
            _( "This rack is empty.  Fill it with raw meat, fish or sausages and try again." ) );
    } else if( fuel <= 0 ) {
        who.add_msg_if_player(
            spec.grain_dryer ?
            _( "There is no charcoal or coal in the grain dryer." ) :
            _( "There is no charcoal in the rack." ) );
    } else if( food > capacity ) {
        who.add_msg_if_player(
            spec.grain_dryer ?
            _( "This dryer is overloaded and blocks airflow.  Remove some contents and try again." ) :
            _( "This rack is overloaded with food, and it blocks the flow of smoke.  Remove some and try again." ) );
        who.add_msg_if_player( _( "You think that you can load about %s %s in it." ),
                               format_volume( capacity ), volume_units_long() );
    } else if( fuel < needed ) {
        if( spec.grain_dryer ) {
            who.add_msg_if_player(
                _( "There is not enough charcoal or coal in the dryer to dry this much food." ) );
            who.add_msg_if_player(
                _( "You need at least %1$s charges of charcoal or coal, and the grain dryer has %2$s inside." ),
                needed, fuel );
        } else {
            who.add_msg_if_player( _( "There is not enough charcoal in the rack to smoke this much food." ) );
            who.add_msg_if_player(
                _( "You need at least %1$s pieces of charcoal, and the smoking rack has %2$s inside." ),
                needed, fuel );
        }
    } else {
        return preparation::ready;
    }
    return preparation::unready;
}

bool ignite( Character &who, map &here, const tripoint_bub_ms &pos )
{
    if( prepare( who, here, pos ) != preparation::ready ) {
        return false;
    }
    const furn_id rack = here.furn( pos );
    const rack_spec &spec = spec_or_default( rack );
    item embers( smoke_plume, calendar::now( who.world() != nullptr ? who.world() : here.world() ) );
    embers.item_counter = to_turns<int>( spec.duration );
    embers.activate();
    item &timer = ccb::domains::maps::add_item_unprocessed( here,  pos, std::move( embers ) );
    if( timer.is_null() ) {
        return false;
    }
    if( !here.furn_set( pos, spec.active ) ) {
        here.i_rem( pos, &timer );
        return false;
    }

    map_stack items = here.i_at( pos );
    units::volume food = 0_ml;
    for( item &it : items ) {
        if( ccb::domains::items::is_smokable( it ) ) {
            ccb::domains::items::process_temperature_rot( it,  1, pos, here, nullptr );
            it.set_flag( flag_PROCESSING );
            food += it.volume();
        }
    }
    int fuel = fuel_required( rack, food );
    for( auto it = items.begin(); it != items.end() && fuel > 0; ) {
        if( !accepts_fuel( rack, it->typeId() ) ) {
            ++it;
            continue;
        }
        const int used = std::min( fuel, std::max( it->charges, 0 ) );
        it->charges -= used;
        fuel -= used;
        if( it->charges <= 0 ) {
            it = items.erase( it );
        } else {
            ++it;
        }
    }
    return true;
}

bool needs_recovery( map &here, const tripoint_bub_ms &pos )
{
    if( !is_active( here.furn( pos ) ) ) {
        return false;
    }
    const map_stack items = here.i_at( pos );
    return live_batch( items ) == 0 || ( items.size() == 1 && is_embers( *items.begin() ) );
}

void reconcile( map &here, const tripoint_bub_ms &pos )
{
    if( needs_recovery( here, pos ) ) {
        stop( here, pos );
    }
}

namespace
{
void finish_smokable_item( map &here, item &it, const time_point &start_time,
                           const time_duration &duration )
{
    if( !ccb::domains::items::is_smokable( it ) || !it.has_flag( flag_PROCESSING ) ) {
        return;
    }
    if( it.get_comestible()->smoking_result == itype_id::NULL_ID() ) {
        it.unset_flag( flag_PROCESSING );
        return;
    }
    ccb::domains::items::calc_rot_while_processing( it, duration );

    item result( it.get_comestible()->smoking_result, start_time + duration );
    if( it.count_by_charges() ) {
        result.charges = it.charges;
    }

    // Set flag to tell set_relative_rot() to calc from bday not now
    result.set_flag( flag_PROCESSING_RESULT );
    ccb::domains::items::set_relative_rot( result, ccb::domains::items::get_relative_rot( it ),
                                           calendar::now( here.world() ) );
    result.unset_flag( flag_PROCESSING_RESULT );

    recipe rec;
    ccb::domains::items::inherit_flags( result, it, rec );
    if( !result.has_flag( flag_NUTRIENT_OVERRIDE ) ) {
        // If the item has "cooks_like" it will be replaced by that item as a component.
        if( !it.get_comestible()->cooks_like.is_empty() ) {
            // Set charges to 1 for stacking purposes.
            it = item( it.get_comestible()->cooks_like, ccb::domains::items::birthday( it ), 1 );
        }
        result.components.add( it );
        // Smoking is always 1:1, so these must be equal for correct kcal/vitamin calculation.
        result.recipe_charges = it.count();
        ccb::domains::items::set_flag_recursive( result, flag_COOKED );
    }

    it = result;
}
} // namespace

void finish( map &here, const tripoint_bub_ms &examp,
             const time_point &start_time )
{
    const furn_id rack = here.furn( examp );
    const rack_spec *spec = find_spec( rack );
    if( spec == nullptr || rack != spec->active ) {
        return;
    }
    const furn_str_id &next_smoker_type = spec->idle;

    map_stack items = here.i_at( examp );
    if( items.empty() ) {
        here.furn_set( examp, next_smoker_type );
        return;
    }

    for( item &it : items ) {
        finish_smokable_item( here, it, start_time, spec->duration );
    }
    here.furn_set( examp, next_smoker_type );
}

void portion::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "source", source );
    out.member( "quantity", quantity );
    out.end_object();
}

void portion::deserialize( const JsonObject &data )
{
    data.read( "source", source, true );
    quantity = data.get_int( "quantity" );
}

void command::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "action", static_cast<int>( action ) );
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "batch", batch );
    out.member( "items", items );
    out.end_object();
}

void command::deserialize( const JsonObject &data )
{
    const int value = data.get_int( "action" );
    if( value < static_cast<int>( operation::fire_bionic ) ||
        value > static_cast<int>( operation::recover ) ) {
        data.throw_error_at( "action", "Invalid smoking rack operation" );
    }
    action = static_cast<operation>( value );
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    batch = data.get_int64( "batch" );
    if( data.get_array( "items" ).size() > max_portions ) {
        data.throw_error_at( "items", "Too many smoking rack items" );
    }
    data.read( "items", items, true );
}

command capture( const Character &who, map &here, const tripoint_bub_ms &pos, operation action )
{
    const tripoint_abs_ms absolute = here.get_abs( pos );
    const furn_id rack = here.furn( pos );
    command request{ action, who.pos_abs(), tool_activity_target::capture( here, absolute ),
                     is_active( rack ) ? live_batch( here.i_at( pos ) ) : 0, {} };
    if( action == operation::remove_food || action == operation::remove_fuel ) {
        for( const item &it : here.i_at( pos ) ) {
            if( removable( it, action, rack ) ) {
                request.items.push_back( { { "map", absolute, { it.uid().get_value() } }, it.count() } );
            }
        }
    }
    return request;
}

bool execute( Character &who, map &here, const command &request,
              std::vector<tripoint_abs_ms> *changed_tiles )
{
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_abs_ms position = request.target.position;
    const int64_t dx = static_cast<int64_t>( position.x() ) - origin.x();
    const int64_t dy = static_cast<int64_t>( position.y() ) - origin.y();
    if( who.mind().activity || who.get_moves() <= 0 || who.is_dead_state() ||
        request.origin != origin ||
        position.z() != origin.z() || dx < -1 || dx > 1 || dy < -1 || dy > 1 ||
        request.target.tool_source || !request.target.matches( here ) ||
        request.items.size() > max_portions ) {
        return false;
    }
    const tripoint_bub_ms pos = here.get_bub( position );
    const furn_id rack = here.furn( pos );
    const bool active = is_active( rack );
    if( ( !is_idle( rack ) && !active ) ||
        ( active ? live_batch( here.i_at( pos ) ) : 0 ) != request.batch ) {
        return false;
    }

    switch( request.action ) {
        case operation::load_food:
        case operation::load_fuel:
        case operation::remove_food:
        case operation::remove_fuel:
            return move_portions( who, here, pos, request, changed_tiles );
        case operation::recover:
            return request.items.empty() && needs_recovery( here, pos ) && stop( here, pos );
        case operation::quench:
            if( !request.items.empty() || !stop( here, pos ) ) {
                return false;
            }
            who.add_msg_if_player( m_info, is_grain_dryer( rack ) ?
                                   _( "You extinguish the grain dryer." ) :
                                   _( "You stop the smoking process." ) );
            return true;
        case operation::fire_bionic: {
            if( !request.items.empty() || !is_idle( rack ) ||
                !who.has_bionic( lighter ) || !ccb::domains::character::enough_power_for( who,  lighter ) ) {
                return false;
            }
            const preparation ready = prepare( who, here, pos, true );
            if( ready == preparation::ejected && changed_tiles ) {
                changed_tiles->push_back( origin );
            }
            if( ready != preparation::ready ) {
                return ready == preparation::ejected;
            }
            const character_action_guard lifetime( who );
            const units::energy power = lighter->power_activate;
            const int moves = to_moves<int>( 1_seconds );
            ccb::domains::character::mod_power_level( who,  -power );
            who.mod_moves( -moves );
            const bool started = firestarter_actor::resolve_firestarter_use( &who, &here, pos,
                                 firestarter_actor::start_type::SMOKER );
            if( !started && lifetime ) {
                ccb::domains::character::mod_power_level( who,  power );
                who.mod_moves( moves );
            }
            return started;
        }
    }
    return false;
}
} // namespace smoking_rack
