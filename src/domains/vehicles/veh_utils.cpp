#include "domains/vehicles/veh_utils.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include "domains/systems/color.h"
#include <functional>
#include <map>
#include "domains/systems/type_id.h"
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/game/sim_world.h"
#include "domains/vehicles/vehicle_remove_part_handler.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/systems/game_constants.h"
#include "domains/items/itype.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

namespace veh_utils
{

bool is_installable_component( const item &component )
{
    return is_crafting_component( component ) ||
           ( component.is_gun() && !component.is_filthy() && !component.has_flag( flag_PSEUDO ) );
}

int calc_xp_gain( const vpart_info &vp, const skill_id &sk, const Character &who )
{
    const auto iter = vp.install_skills.find( sk );
    if( iter == vp.install_skills.end() ) {
        return 0;
    }

    // how many levels are we above the requirement?
    const int lvl = std::max( static_cast<int>( who.get_skill_level( sk ) ) - iter->second, 1 );

    // scale xp gain per hour according to relative level
    // 0-1: 60 xp /h
    //   2: 15 xp /h
    //   3:  6 xp /h
    //   4:  4 xp /h
    //   5:  3 xp /h
    //   6:  2 xp /h
    //  7+:  1 xp /h
    return std::ceil( to_moves<double>( vp.install_moves ) /
                      to_moves<int>( 1_minutes * std::pow( lvl, 2 ) ) );
}

vehicle_part *most_repairable_part( vehicle &veh, Character &who )
{
    const temp_crafting_inventory &inv = who.crafting_inventory();
    scoped_provider_quality_cache qualities( inv );
    vehicle_part *vp_broken = nullptr;
    vehicle_part *vp_most_damaged = nullptr;
    int most_damage = 0;
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        const vpart_info &info = vpr.info();
        if( vp.removed
            || !vp.is_repairable()
            || ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( veh,  vp, who ) ) {
            continue;
        }

        if( vp.is_broken() ) {
            if( who.meets_skill_requirements( info.install_skills ) &&
                info.install_requirements().can_make_with_inventory( &who, inv, is_installable_component ) ) {
                vp_broken = &vp;
            }
            continue;
        }

        if( who.meets_skill_requirements( info.repair_skills ) ) {
            const requirement_data reqs = info.repair_requirements() * ccb::domains::items::repairable_levels( vp.get_base() );
            if( reqs.can_make_with_inventory( &who, inv, is_crafting_component ) ) {
                const int repairable_damage = vp.get_base().damage();
                if( repairable_damage > most_damage ) {
                    most_damage = repairable_damage;
                    vp_most_damaged = &vp;
                }
            }
        }
    }
    return vp_most_damaged != nullptr ? vp_most_damaged : vp_broken;
}

bool repair_part( map &here, vehicle &veh, vehicle_part &pt, Character &who )
{
    // A queued repair can outlive the damage it was meant to fix.
    if( !pt.is_broken() && !pt.is_repairable() ) {
        return false;
    }
    const vpart_info &vp = pt.info();

    const requirement_data reqs = pt.is_broken()
                                  ? vp.install_requirements()
                                  : vp.repair_requirements() * ccb::domains::items::repairable_levels( pt.get_base() );

    const bool require_reach = ( who.world() != nullptr && who.world()->controls() != nullptr ) ?
                               who.world()->controls()->controlled( who ) : who.has_native_player_control();
    const temp_crafting_inventory &inv = who.crafting_inventory( who.pos_bub(), pickup_range,
                                         require_reach );
    temp_crafting_inventory map_inv;
    // allow NPCs to use welding rigs they can't see ( on the other side of a vehicle )
    // as they have the handicap of not being able to use the veh interaction menu
    // or able to drag a welding cart etc.
    map_inv.form_from_map( who.pos_bub(), pickup_range, &who, require_reach );
    const std::function<bool( const item & )> component_filter = pt.is_broken() ?
            is_installable_component : is_crafting_component;
    if( !reqs.can_make_with_inventory( &who, inv, component_filter ) ) {
        who.add_msg_if_player( m_info, _( "You don't meet the requirements to repair the %s." ),
                               pt.name() );
        return false;
    }

    // Select all required components and tools before consuming anything so a pending
    // or cancelled ChoiceSession prompt never repairs or replaces parts for free.
    std::vector<comp_selection<item_comp>> selected_items;
    selected_items.reserve( reqs.get_components().size() );
    for( const auto &e : reqs.get_components() ) {
        comp_selection<item_comp> sel = ccb::domains::character::select_item_component(
                                            who, e, 1, map_inv, false, component_filter );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        selected_items.push_back( std::move( sel ) );
    }
    std::vector<comp_selection<tool_comp>> selected_tools;
    selected_tools.reserve( reqs.get_tools().size() );
    for( const auto &e : reqs.get_tools() ) {
        comp_selection<tool_comp> sel =
            ccb::domains::character::select_tool_component( who, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        selected_tools.push_back( std::move( sel ) );
    }

    // Consume items, extracting any base item needed to replace a broken part.
    item base;
    if( who.has_trait( trait_DEBUG_HS ) ) {
        base = item( vp.base_item );
    }
    for( const comp_selection<item_comp> &sel : selected_items ) {
        for( item &obj : who.consume_items( sel, 1, component_filter, true, false, pt.is_broken() ) ) {
            if( obj.typeId() == vp.base_item ) {
                base = obj;
            }
        }
    }
    if( pt.is_broken() && base.is_null() ) {
        return false;
    }

    for( const comp_selection<tool_comp> &sel : selected_tools ) {
        ccb::domains::character::consume_tools( who, sel, 1 );
    }

    who.invalidate_crafting_inventory();

    for( const auto &sk : pt.is_broken() ? vp.install_skills : vp.repair_skills ) {
        who.practice( sk.first, calc_xp_gain( vp, sk.first, who ) );
    }

    // If part is broken, it will be destroyed and references invalidated
    const std::string partname = pt.name( false );
    const std::string startdurability = ccb::domains::items::damage_indicator( pt.get_base() );
    if( pt.is_broken() ) {
        const vpart_id vpid = pt.info().id;
        const tripoint_rel_ms mount = pt.mount_pos3();
        const units::angle direction = pt.direction;
        const std::string variant = pt.variant;
        here.spawn_items( who.pos_bub( here ), pt.pieces_for_broken_part( calendar::now( here.world() ) ) );
        DefaultRemovePartHandler handler( here );
        ccb::domains::vehicles::topology::remove_part( veh,  pt, handler );
        const int partnum = ccb::domains::vehicles::topology::install_part( veh,  here, mount, vpid, std::move( base ) );
        if( partnum >= 0 ) {
            vehicle_part &vp = veh.part( partnum );
            vp.direction = direction;
            vp.variant = variant;
        }
        ccb::domains::vehicles::topology::part_removal_cleanup( veh,  here );
        who.add_msg_if_player( m_good, _( "You replace the %1$s's %2$s. (was %3$s)" ),
                               veh.name, partname, startdurability );
    } else {
        // Damage faults such as a bent handle contribute to degradation().
        // Remove them before restoring HP, or every repair leaves the same damage
        // behind.  Dedicated engine faults and permanent wear are not repaired here.
        item &part_item = *veh.part_base( veh.index_of_part( &pt ) );
        while( ccb::domains::items::has_fault_of_type( part_item,  "mechanical_damage" ) ) {
            ccb::domains::items::remove_single_fault_of_type( part_item,  "mechanical_damage" );
        }
        veh.set_hp( pt, pt.info().durability, true );
        who.add_msg_if_player( m_good, _( "You repair the %1$s's %2$s. (was %3$s)" ),
                               veh.name, partname, startdurability );
    }
    return true;
}

bool unload_solid_fuel( Character &who, map &here, vehicle &target, const itype_id &fuel )
{
    static const itype_id battery( "battery" );
    static const itype_id plutonium( "plut_cell" );
    if( !fuel.is_valid() || fuel == battery || fuel->phase != phase_id::SOLID ) {
        return false;
    }
    const int per_item = fuel == plutonium ? PLUTONIUM_CHARGES : 1;
    const auto store = []( const vehicle_part & part ) {
        return !part.removed && !part.is_fake && !part.has_flag( vp_flag::carried_flag );
    };
    const int available = std::min<int64_t>( target.fuel_left( here, fuel, store ), INT_MAX );
    const int drain = available - available % per_item;
    if( drain <= 0 ) {
        return false;
    }
    const int drained = ccb::domains::vehicles::fuel::drain( target,  here, fuel, drain, store );
    if( drained <= 0 ) {
        return false;
    }
    who.i_add( item( fuel, calendar::now( who.world() ), drained / per_item ) );
    return true;
}

} // namespace veh_utils

veh_menu_item &veh_menu_item::text( const std::string &text )
{
    this->_text = text;
    return *this;
}

veh_menu_item &veh_menu_item::text_color( const nc_color text_color )
{
    this->_text_color = text_color;
    return *this;
}

veh_menu_item &veh_menu_item::desc( const std::string &desc )
{
    this->_desc = desc;
    return *this;
}

veh_menu_item &veh_menu_item::symbol( const int symbol )
{
    this->_symbol = symbol;
    return *this;
}

veh_menu_item &veh_menu_item::symbol_color( const nc_color symbol_color )
{
    this->_symbol_color = symbol_color;
    return *this;
}

veh_menu_item &veh_menu_item::enable( const bool enable )
{
    this->_enabled = enable;
    return *this;
}

veh_menu_item &veh_menu_item::select( const bool select )
{
    this->_selected = select;
    return *this;
}

veh_menu_item &veh_menu_item::skip_theft_check( const bool skip_theft_check )
{
    this->_check_theft = !skip_theft_check;
    return *this;
}

veh_menu_item &veh_menu_item::skip_locked_check( const bool skip_locked_check )
{
    this->_check_locked = !skip_locked_check;
    return *this;
}

veh_menu_item &veh_menu_item::hotkey( const char hotkey_char )
{
    this->_hotkey_action = std::nullopt;
    this->_hotkey_char = hotkey_char;
    return *this;
}

veh_menu_item &veh_menu_item::hotkey( const std::string &action )
{
    this->_hotkey_action = action;
    this->_hotkey_char = std::nullopt;
    return *this;
}

veh_menu_item &veh_menu_item::hotkey_auto()
{
    this->_hotkey_char = std::nullopt;
    this->_hotkey_action = std::nullopt;
    return *this;
}

veh_menu_item &veh_menu_item::on_submit( const std::function<void()> &on_submit )
{
    this->_on_submit = on_submit;
    return *this;
}

veh_menu_item &veh_menu_item::on_select( const std::function<void()> &on_select )
{
    this->_on_select = on_select;
    return *this;
}

veh_menu_item &veh_menu_item::keep_menu_open( const bool keep_menu_open )
{
    this->_keep_menu_open = keep_menu_open;
    return *this;
}

veh_menu_item &veh_menu_item::location( const std::optional<tripoint> &location )
{
    this->_location = location;
    return *this;
}

veh_menu::veh_menu( vehicle &veh, const std::string &title ): veh( veh )
{
    this->title = title;
}

veh_menu::veh_menu( vehicle *veh, const std::string &title ): veh( *veh )
{
    this->title = title;
}

veh_menu_item &veh_menu::add( const std::string &txt )
{
    veh_menu_item item;
    item._text = txt;
    this->items.push_back( item );
    return items.back();
}

size_t veh_menu::get_items_size() const
{
    return items.size();
}

std::vector<veh_menu_item> veh_menu::get_items() const
{
    return items;
}

void veh_menu::sort( const std::function<int( const veh_menu_item &a, const veh_menu_item &b )>
                     &comparer )
{
    std::sort( items.begin(), items.end(), comparer );
}

std::vector<tripoint> veh_menu::get_locations() const
{
    std::vector<tripoint> locations;

    for( const veh_menu_item &it : items ) {
        if( it._location.has_value() ) {
            locations.push_back( it._location.value() );
        }
    }

    return locations;
}

void veh_menu::reset( bool keep_last_selected )
{
    last_selected = keep_last_selected ? last_selected : std::nullopt;
    items.clear();
}

bool veh_menu::query()
{
    if( items.empty() ) {
        debugmsg( "veh_menu::query() called with empty items" );
        return false;
    }
    ccb::sim::prompts::VehMenuPromptSpec spec;
    spec.title = title;
    spec.last_selected = last_selected;
    spec.entries.reserve( items.size() );
    for( const veh_menu_item &it : items ) {
        ccb::sim::prompts::VehMenuEntrySpec entry;
        entry.text = it._text;
        entry.desc = it._desc;
        entry.symbol = it._symbol;
        entry.symbol_color = { it._symbol_color.to_color_pair_index(), it._symbol_color.is_bold(), it._symbol_color.is_blink() };
        entry.text_color = { it._text_color.to_color_pair_index(), it._text_color.is_bold(), it._text_color.is_blink() };
        if( it._location.has_value() ) {
            entry.location = ccb::protocol::world_coord{ it._location->x, it._location->y, it._location->z };
        }
        entry.enabled = it._enabled;
        entry.selected = it._selected;
        entry.hotkey_char = it._hotkey_char;
        entry.hotkey_action = it._hotkey_action;
        if( it._check_locked && veh.is_locked ) {
            entry.enabled = false;
            if( !entry.desc.empty() ) {
                entry.desc += "\n";
            }
            entry.desc += _( "Vehicle is locked." );
        }
        spec.entries.push_back( std::move( entry ) );
    }
    spec.on_highlight_index = [this]( const int idx ) {
        if( idx >= 0 && static_cast<size_t>( idx ) < items.size() && items[idx]._on_select ) {
            items[idx]._on_select();
        }
    };
    const ccb::sim::prompts::VehMenuPromptResult res =
        ccb::sim::prompts::choose_veh_menu_index( spec );
    if( res.highlighted_index >= 0 ) {
        last_selected = res.highlighted_index;
    }
    if( res.selected_index < 0 || static_cast<size_t>( res.selected_index ) >= items.size() ) {
        return false;
    }
    const veh_menu_item &chosen = items[static_cast<size_t>( res.selected_index )];
    ccb::sim::WorldRuntime *const wr = veh.world();
    if( chosen._check_theft && wr != nullptr && wr->primary_character() != nullptr &&
        !veh.handle_potential_theft( wr->player() ) ) {
        return false;
    }
    if( !chosen._on_submit ) {
        debugmsg( "selected veh_menu_item has no attached std::function" );
        return false;
    }
    chosen._on_submit();
    if( wr != nullptr && wr->sim_world() != nullptr && !wr->sim_world()->swapping_dimensions &&
        wr->active_map_context() != nullptr ) {
        map &here = wr->current_map();
        veh.refresh();
        here.invalidate_visibility_cache();
        here.invalidate_map_cache( here.get_abs_sub().z() );
    }
    return chosen._keep_menu_open;
}
