#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );
static const itype_id itype_plut_cell( "plut_cell" );

namespace ccb::internal::crafting_split
{

std::optional<item_location> wield_craft( Character &p, item &craft )
{
    if( p.wield( craft, std::nullopt, false ) ) {
        item_location weapon = p.get_wielded_item();
        if( weapon->invlet ) {
            p.add_msg_if_player( m_info, _( "Wielding %c - %s" ), weapon->invlet, weapon->display_name() );
        } else {
            p.add_msg_if_player( m_info, _( "Wielding - %s" ), weapon->display_name() );
        }
        return weapon;
    }
    return std::nullopt;
}

item_location set_item_inventory( Character &p, item &newit )
{
    item_location ret_val = item_location::nowhere;
    if( newit.made_of( phase_id::LIQUID ) ) {
        liquid_handler::handle_all_or_npc_liquid( p, newit, pickup_range );
    } else {
        p.inventory_state().inv->assign_empty_invlet( newit, p );
        // We might not have space for the item
        if( !p.can_pickVolume( newit ) ) { //Accounts for result_mult
            put_into_vehicle_or_drop( p, item_drop_reason::too_large, { newit } );
        } else if( !ccb::domains::character::can_pickWeight( p,  newit, false ) ) {
            put_into_vehicle_or_drop( p, item_drop_reason::too_heavy, { newit } );
        } else {
            ret_val = p.i_add( newit );
            ccb::sim::messages::push( p.world(),  m_info, "%c - %s",
                                      ret_val->invlet == 0 ? ' ' : ret_val->invlet,
                                      ret_val->tname() );
        }
    }
    return ret_val;
}

/**
 * Helper for @ref set_item_map_or_vehicle
 * This is needed to still get a valid item_location if overflow occurs
 */
item_location set_item_map( map &here, const tripoint_bub_ms &loc, item &newit )
{
    // Includes loc
    for( const tripoint_bub_ms &tile : closest_points_first( loc, 2 ) ) {
        // Pass false to disallow overflow, null_item_reference indicates failure.
        item *it_on_map = &here.add_item_or_charges( tile, newit, false );
        if( it_on_map != &null_item_reference() ) {
            return item_location( map_cursor( here, tile ), it_on_map );
        }
    }
    debugmsg( "Could not place %s on map near (%d, %d, %d)", newit.tname(), loc.x(), loc.y(), loc.z() );
    return item_location();
}

/**
 * Place `copies` identical instances of `exemplar` near `loc`. Emits a debugmsg
 * if any copies cannot fit after exhausting the target tile and its overflow
 * neighborhood, matching the bounded-failure contract of per-item set_item_map.
 */
void set_item_map_copies( map &here, const tripoint_bub_ms &loc, item &exemplar, int copies )
{
    int remaining = copies;
    item &first_added = here.add_item_or_charges( loc, exemplar, remaining, true );
    const bool total_failure = &first_added == &null_item_reference();
    if( total_failure ) {
        debugmsg( "Could not place %d %s on map near (%d, %d, %d)", copies, exemplar.tname(),
                  loc.x(), loc.y(), loc.z() );
        return;
    }
    if( remaining > 0 ) {
        debugmsg( "Could not place %d of %d %s on map near (%d, %d, %d); overflow neighborhood full",
                  remaining, copies, exemplar.tname(), loc.x(), loc.y(), loc.z() );
    }
}

/**
 * Set an item on the map or in a vehicle and return the new location
 */
item_location set_item_map_or_vehicle( const Character &p, const tripoint_bub_ms &loc,
                                       item &newit )
{
    if( p.world() == nullptr || p.world()->active_map_context() == nullptr ) {
        return item_location();
    }
    map &here = p.world()->current_map();
    if( const std::optional<vpart_reference> vp = here.veh_at( loc ).cargo() ) {
        vehicle &veh = vp->vehicle();
        if( const std::optional<vehicle_stack::iterator> it = veh.add_item( here, vp->part(), newit ) ) {
            p.add_msg_player_or_npc(
                //~ %1$s: name of item being placed, %2$s: vehicle part name
                pgettext( "item, furniture", "You put the %1$s on the %2$s." ),
                pgettext( "item, furniture", "<npcname> puts the %1$s on the %2$s." ),
                ( *it )->tname(), vp->part().name() );

            return item_location( vehicle_cursor( veh, vp->part_index() ), & **it );
        }

        // Couldn't add the in progress craft to the target part, so drop it to the map.
        p.add_msg_player_or_npc(
            //~ %1$s: vehicle part name, %2$s: name of the item being placed
            pgettext( "furniture, item", "Not enough space on the %1$s. You drop the %2$s on the ground." ),
            pgettext( "furniture, item",
                      "Not enough space on the %1$s. <npcname> drops the %2$s on the ground." ),
            vp->part().name(), newit.tname() );

        return set_item_map( here, loc, newit );

    } else {
        if( here.has_furn( loc ) ) {
            const furn_t &workbench = here.furn( loc ).obj();
            p.add_msg_player_or_npc(
                //~ %1$s: name of item being placed, %2$s: vehicle part name
                pgettext( "item, furniture", "You put the %1$s on the %2$s." ),
                pgettext( "item, furniture", "<npcname> puts the %1$s on the %2$s." ),
                newit.tname(), workbench.name() );
        } else {
            p.add_msg_player_or_npc(
                pgettext( "item", "You put the %s on the ground." ),
                pgettext( "item", "<npcname> puts the %s on the ground." ),
                newit.tname() );
        }
        return set_item_map( here, loc, newit );
    }
}

std::optional<tripoint_bub_ms> craft_placement_target(
    const Character &ch, std::optional<tripoint_bub_ms> target, bool always_start_on_ground )
{
    if( always_start_on_ground ) {
        return ch.pos_bub();
    }

    // Check if we are standing next to a workbench. If so, just use that.
    float best_bench_multi = 0.0f;
    if( ch.world() == nullptr || ch.world()->active_map_context() == nullptr ) {
        return target;
    }
    map &here = ch.world()->current_map();
    for( const tripoint_bub_ms &adj : here.points_in_radius( ch.pos_bub(), 1 ) ) {
        if( here.dangerous_field_at( adj ) ||
            get_craft_reservations( *ch.world() ).craft_site_reserved( here.get_abs( adj ) ) ) {
            continue;
        }
        if( const cata::value_ptr<furn_workbench_info> &wb = here.furn( adj ).obj().workbench ) {
            if( wb->multiplier > best_bench_multi ) {
                best_bench_multi = wb->multiplier;
                target = adj;
            }
        } else if( const std::optional<vpart_reference> vp = here.veh_at(
                adj ).part_with_feature( "WORKBENCH", true ) ) {
            if( const std::optional<vpslot_workbench> &wb_info = vp->part().info().workbench_info ) {
                if( wb_info->multiplier > best_bench_multi ) {
                    best_bench_multi = wb_info->multiplier;
                    target = adj;
                }
            } else {
                debugmsg( "part '%s' with WORKBENCH flag has no workbench info", vp->part().name() );
            }
        }
    }

    return target;
}

bool step_has_env_requirements( const recipe_step &step )
{
    return !step.requirements.get_tools().empty()
           || !step.requirements.get_qualities().empty();
}

// True when the step owns a charged allocation (step tool or root-derived share)
// that needs draining even if the step has no step-level env requirement.
bool step_has_charged_alloc( const item &craft, int idx )
{
    const std::vector<std::vector<step_tool_alloc>> &allocs = ccb::domains::items::get_step_tool_allocs( craft );
    if( idx < 0 || idx >= static_cast<int>( allocs.size() ) ) {
        return false;
    }
    for( const step_tool_alloc &a : allocs[idx] ) {
        if( a.step_count_units > 0 ) {
            return true;
        }
    }
    return false;
}

// A claim of any kind needs the poll too: the lease is slid by a tick that completes,
// so a step holding only its craft site would otherwise let that site expire under it.
bool step_wants_env_poll( const item &craft, const recipe_step &step, int idx )
{
    return step_has_env_requirements( step ) || step_has_charged_alloc( craft, idx ) ||
           !ccb::domains::items::get_reservations( craft ).empty() || ccb::domains::items::get_reserved_tile( craft ).has_value();
}

Character *resolve_crafter( ccb::sim::WorldRuntime *rt, const character_id &cid )
{
    if( !cid.is_valid() || rt == nullptr ) {
        return nullptr;
    }
    Character &u = rt->u();
    if( u.getID() == cid ) {
        return &u;
    }
    return rt->creatures() != nullptr ? rt->creatures()->find_npc( cid ) : nullptr;
}

step_source_context resolve_step_source( ccb::sim::WorldRuntime *rt, const item &craft,
        const item_location &loc )
{
    Character *carrier = ( loc.where_recursive() == item_location::type::character ) ?
                         loc.carrier() : nullptr;
    if( rt == nullptr ) {
        rt = carrier != nullptr ? carrier->world() : loc.world();
    }
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return step_source_context{};
    }
    const map &m = rt->current_map();
    step_source_context src;
    src.origin = m.get_bub( loc.pos_abs() );
    src.radius = pickup_range;
    if( loc.where_recursive() == item_location::type::character ) {
        src.present_char = carrier;
    } else {
        Character *crafter = resolve_crafter( rt, ccb::domains::items::get_crafter_id( craft ) );
        if( crafter != nullptr && rl_dist( crafter->pos_bub( m ), src.origin ) <= src.radius ) {
            src.present_char = crafter;
        }
    }
    return src;
}

// The character whose charges back a passive debit: the holder of a held craft,
// otherwise the recorded crafter.
Character *resolve_consume_crafter( ccb::sim::WorldRuntime *rt, const item &craft,
                                    const item_location &loc )
{
    if( loc.where_recursive() == item_location::type::character ) {
        return loc.carrier();
    }
    return resolve_crafter( rt, ccb::domains::items::get_crafter_id( craft ) );
}

// Ordered so `> ok` means the caller must pause.
// Charges (count units) consumed through `count` 5% buckets.  Front-loads the
// remainder at bucket 0 and caps at the step total.
int step_bucket_cumulative( int total, int count )
{
    if( count <= 0 ) {
        return 0;
    }
    return std::min( total, total % 20 + count * ( total / 20 ) );
}

// Charges still owed to reach `targets`.  Allocations whose share rounds to nothing are
// advanced in place.  Shared with the reservation preflight so the predicted draw and
// the real one cannot drift.
std::vector < pending_tool_debit > collect_step_tool_debits(
    const std::vector < std::vector < step_tool_alloc>> &allocs, const std::vector < int > &targets,
    bool pin_to_map, std::vector < settled_tool_bucket > *settled )
{
    std::vector < pending_tool_debit > debits;
    const auto settle = [settled]( int s, int a, int tgt ) {
        if( settled != nullptr ) {
            settled->push_back( { s, a, tgt } );
        }
    };
    for( int s = 0; s < static_cast < int >( allocs.size() ) &&
         s < static_cast < int >( targets.size() ); ++s ) {
        const int tgt = targets[s];
        for( int a = 0; a < static_cast < int >( allocs[s].size() ); ++a ) {
            const step_tool_alloc &alloc = allocs[s][a];
            if( alloc.sel.comp.count <= 0 || tgt <= alloc.consumed_buckets ) {
                continue;
            }
            if( alloc.step_count_units <= 0 ) {
                settle( s, a, tgt );
                continue;
            }
            const int units = step_bucket_cumulative( alloc.step_count_units, tgt ) -
                              step_bucket_cumulative( alloc.step_count_units, alloc.consumed_buckets );
            if( units <= 0 ) {
                settle( s, a, tgt );
                continue;
            }
            // Pin player- and both-sourced charges to the map when the crafter
            // cannot reach the craft, so the preflight and the debit both hit the
            // charges sitting at the craft rather than an absent crafter's pack.
            usage_from eff = alloc.sel.use_from;
            if( pin_to_map && ( eff == usage_from::both || eff == usage_from::player ) ) {
                eff = usage_from::map;
            }
            debits.push_back( { alloc.sel, eff, units, s, a, tgt } );
        }
    }
    return debits;
}

// Charges each pool owes, aggregated per type so a shared pool cannot pass per
// allocation and fail in total.
void aggregate_tool_debits( const std::vector < pending_tool_debit > &debits,
                            std::map < itype_id, int > &need_player,
                            std::map < itype_id, int > &need_map,
                            std::map < itype_id, int > &need_both )
{
    for( const pending_tool_debit &d : debits ) {
        const int qty = d.units * item::find_type( d.sel.comp.type )->charge_factor();
        switch( d.eff_use ) {
            case usage_from::player:
                need_player[d.sel.comp.type] += qty;
                break;
            case usage_from::map:
                need_map[d.sel.comp.type] += qty;
                break;
            case usage_from::both:
                need_both[d.sel.comp.type] += qty;
                break;
            default:
                break;
        }
    }
}

void release_step_resources( const ccb::sim::WorldRuntime *const world, item &craft )
{
    if( !craft.is_craft() ) {
        return;
    }
    const int64_t token = ccb::domains::items::peek_reservation_owner_token( craft );
    const ccb::sim::WorldRuntime *const wr = world != nullptr ? world : craft.runtime_state().world;
    if( token != 0 && wr != nullptr ) {
        get_craft_reservations( *wr ).erase( token );
    }
    ccb::domains::items::set_reservations( craft,  {} );
    ccb::domains::items::set_reserved_tile( craft,  std::nullopt );
    ccb::domains::items::set_reservation_expiry( craft,  calendar::before_time_starts );
    ccb::domains::items::set_reservation_search_attempts( craft,  0 );
    ccb::domains::items::set_reservation_pool_fingerprint( craft,  0 );
    ccb::domains::items::set_reservation_pause_reason( craft,  0 );
}

void release_step_resources( item &craft )
{
    release_step_resources( craft.runtime_state().world, craft );
}

// where_recursive, so a craft inside a carried container is not read as grounded.
std::optional < tripoint_abs_ms > craft_site_tile( const item_location &loc )
{
    if( loc.where_recursive() == item_location::type::character ) {
        return std::nullopt;
    }
    return loc.pos_abs();
}

// What the player is told.  `deferred` describes this tick's work rather than the world,
// so it reports whatever the last search actually concluded and stays silent.
uint8_t pause_reason_for( acquire_outcome outcome )
{
    return static_cast < uint8_t >( outcome == acquire_outcome::deferred
                                    ? acquire_outcome::undetermined
                                    : outcome );
}

// Announces on transition only.  A step retries every minute, so reporting each failure
// would repeat the same line sixty times an hour, and the stored reason is what makes a
// later recurrence a transition again.  Only the player's own crafts announce; an NPC's
// pause is still stored, so it explains itself when the craft is examined.
void craft_note_reservation_pause( const ccb::sim::WorldRuntime *const rt, item &craft,
                                   acquire_outcome outcome )
{
    const uint8_t reason = pause_reason_for( outcome );
    const uint8_t previous = ccb::domains::items::get_reservation_pause_reason( craft );
    ccb::domains::items::set_reservation_pause_reason( craft,  reason );
    if( reason == previous || rt == nullptr ||
        ccb::domains::items::get_crafter_id( craft ) != rt->player().getID() ) {
        return;
    }
    switch( static_cast < acquire_outcome >( reason ) ) {
        case acquire_outcome::provider_lost:
            ccb::sim::messages::push( rt, m_warning, _( "Something %s was set up to use is out of reach now." ),
                                      craft.tname() );
            break;
        case acquire_outcome::infeasible:
            ccb::sim::messages::push( rt, m_warning,
                                      _( "The tools in reach cannot cover every part of %s at once." ),
                                      craft.tname() );
            break;
        case acquire_outcome::undetermined:
            ccb::sim::messages::push( rt, m_warning, _( "You can't work out which tools to set aside for %s." ),
                                      craft.tname() );
            break;
        default:
            break;
    }
}

// A reserved provider is hidden from every inventory query, so an allocation a binding
// already covers must not be re-checked against one.
bool tool_covered_by_binding( const item &craft, const itype_id &type )
{
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        if( b.established() &&
            b.req == craft_reservation::requirement_kind::presence_tool &&
            b.tool_type == type ) {
            return true;
        }
    }
    return false;
}

// Call only past every gate, or a craft paused for charges renews its lease forever.
void craft_refresh_reservation_lease( item &craft, time_point now,
                                      const item_location &loc )
{
    if( !craft.is_craft() || ccb::domains::items::peek_reservation_owner_token( craft ) == 0 ) {
        return;
    }
    // Derived, not owned: a craft in vehicle cargo changes tile with no copy and no hook.
    ccb::domains::items::set_reserved_tile( craft,  craft_site_tile( loc ) );
    ccb::domains::items::set_reservation_expiry( craft,  now + 1_hours );
    const ccb::sim::WorldRuntime *const wr = loc.world() != nullptr ? loc.world()
            : craft.runtime_state().world;
    if( wr != nullptr ) {
        get_craft_reservations( *wr ).rebuild_for_craft( loc );
    }
}

std::string compose_unattend_message( const item &craft, const recipe_step &step )
{
    if( !step.unattend_message.empty() ) {
        return step.unattend_message.translated();
    }
    return string_format( _( "%s is ready." ), ccb::domains::items::get_making( craft ).result_name() );
}

bool activity_targets_loc( const Character &c, const item_location &loc )
{
    return ( c.mind().activity.id() == ACT_CRAFT || c.mind().activity.id() == ACT_CRAFT_WAIT )
           && !c.mind().activity.targets.empty()
           && c.mind().activity.targets.back() == loc;
}

std::optional < tripoint_bub_ms > craft_loc_for_complete( ccb::sim::WorldRuntime *rt,
        const item_location &loc )
{
    if( loc.where_recursive() == item_location::type::character ) {
        return std::nullopt;
    }
    if( rt == nullptr ) {
        rt = loc.world();
    }
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    return rt->current_map().get_bub( loc.pos_abs() );
}

// 5% bucket count (0..20) a step should reach at progress fraction `f`.  Bucket
// 0 (entry) fires at fraction 0; the final 5% is never charged.
int step_buckets_for_fraction( double f )
{
    if( f <= 0.0 ) {
        return 1;
    }
    return std::min( 20, 1 + std::min( static_cast < int >( std::floor( f * 20.0 ) ), 19 ) );
}

void spill_disassembly_contents( item &value, std::vector < disassembly_extra > *extras )
{
    if( value.is_container() ) {
        for( item_pocket *pocket : value.get_contents().get_pockets( []( const item_pocket & pocket ) {
        return !pocket.get_pocket_data()->_no_unload && !pocket.is_type( pocket_type::E_FILE_STORAGE ) &&
                   !pocket.is_type( pocket_type::CORPSE ) && !pocket.is_type( pocket_type::CABLE );
        } ) ) {
            if( extras ) {
                for( const item *content : pocket->all_items_top() ) {
                    extras->push_back( { *content, false } );
                }
            }
            pocket->clear_items();
        }
        value.on_contents_changed();
    }
}

// Operates only on a detached item or during the callback-free source debit.
// Pocket filtering is the same as native spill_contents, including no_unload.
void strip_disassembly_contents( item &value, std::vector < disassembly_extra > *extras,
                                 const time_point &now )
{
    auto removed = value.remove_items_with( []( const item & part ) {
        return !ccb::domains::items::is_irremovable( part ) && ( part.is_gunmod() || ccb::domains::items::is_toolmod( part ) ||
                                           ( part.is_magazine() && !part.is_tool() ) );
    } );
    if( extras ) {
        for( item &part : removed ) {
            extras->push_back( { std::move( part ), true } );
        }
    }
    if( !value.has_flag( flag_NO_UNLOAD ) && ( value.is_gun() || value.is_tool() ) &&
        value.charges > 0 && !value.ammo_current().is_null() ) {
        if( extras ) {
            item ammo( value.ammo_current(), now );
            ammo.charges = value.charges;
            if( value.is_tool() && value.ammo_current() == itype_plut_cell ) {
                ammo.charges /= PLUTONIUM_CHARGES;
            }
            if( ammo.charges > 0 ) {
                extras->push_back( { std::move( ammo ), true } );
            }
        }
        value.charges = 0;
    }
    if( value.has_flag( flag_id( "RADIO_MOD" ) ) ) {
        if( extras ) {
            extras->push_back( { item( itype_id( "radio_mod" ) ), true } );
        }
        for( const char *flag : {
                 "RADIO_ACTIVATION", "RADIO_MOD", "RADIOSIGNAL_1",
                 "RADIOSIGNAL_2", "RADIOSIGNAL_3", "RADIOCARITEM"
             } ) {
            value.unset_flag( flag_id( flag ) );
        }
    }
    spill_disassembly_contents( value, extras );
}

item_location place_disassembly_result( Character &who, map &here, item_location source,
                                        const tripoint_bub_ms &position )
{
    if( !source ) {
        return {};
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto generation = who.mind().activity.identity_generation();
    const auto origin = who.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && who.mind().activity.identity_generation() == generation &&
               who.pos_abs() == origin;
    };
    if( here.veh_at( position ).cargo() && ccb::domains::items::is_bucket_nonempty( *(source) ) ) {
        item emptied( *source );
        std::vector < disassembly_extra > contents;
        spill_disassembly_contents( emptied, &contents );
        std::vector < item_location > spilled;
        for( disassembly_extra &content : contents ) {
            item &stored = ccb::domains::maps::add_item_unprocessed( here,  position, std::move( content.value ) );
            if( !stored.is_null() ) {
                spilled.emplace_back( map_cursor( here, position ), &stored );
            }
        }
        // The original bucket is debited before any native spill/drop callback.
        // All not-yet-handled contents remain real items if it interrupts us.
        spill_disassembly_contents( *source, nullptr );
        source.on_contents_changed();
        for( const item_location &liquid : spilled ) {
            if( !continuing() || !source ||
                !source->stacks_with( emptied, true, false, false, 0, 999, true ) ) {
                return source;
            }
            if( liquid ) {
                ccb::domains::maps::transfer_item_or_charges( here,  position, liquid, item( *liquid ), who, 1, true );
            }
        }
        if( !continuing() || !source ||
            !source->stacks_with( emptied, true, false, false, 0, 999, true ) ) {
            return source;
        }
    }
    // A spill callback may remove or replace the vehicle. Resolve cargo again.
    if( const auto cargo = here.veh_at( position ).cargo() ) {
        if( const auto placed = cargo->vehicle().add_item( here, cargo->part(), *source ) ) {
            item_location result( vehicle_cursor( cargo->vehicle(), cargo->part_index() ), & **placed );
            source.remove_item();
            return result;
        }
    }
    item_location result;
    ccb::domains::maps::transfer_item_or_charges( here,  position, source, item( *source ), who, 1, true, &result );
    return result ? result : source;
}

void deliver_immediate_disassembly_liquids( Character &who, std::vector < item_location > &liquids )
{
    const character_action_guard lifetime( who );
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = who.world()->current_map();
    const auto context = here.get_context_reference();
    const auto generation = who.mind().activity.identity_generation();
    while( lifetime && context && who.mind().activity.identity_generation() == generation &&
           !liquids.empty() ) {
        if( ( who.world()->controls() != nullptr ?
              who.world()->controls()->controlled( who ) : who.has_native_player_control() ) &&
            ( &who != &who.world()->player() ||
              ( who.world()->mp_hooks() != nullptr &&
                who.world()->mp_hooks()->is_client_mode( *who.world() ) ) ) ) {
            return; // Only the operator's frontend may choose a destination.
        }
        if( !activity_liquid_handling::process_activity_liquids( who, liquids ) ) {
            return;
        }
    }
}

} // namespace ccb::internal::crafting_split
