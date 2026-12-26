#include "domains/crafting/craft_command.h"

#include "domains/systems/coordinates.h"
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/crafting/craft_command_internal.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

static std::list<item> sane_consume_items( const comp_selection<item_comp> &it, Character *crafter,
        map &m, int batch, const std::function<bool( const item & )> &filter )
{
    const std::vector<pocket_data> it_pkt = it.comp.type->pockets;
    if( ( item::count_by_charges( it.comp.type ) && it.comp.count > 0 ) ||
    !std::any_of( it_pkt.begin(), it_pkt.end(), []( const pocket_data & p ) {
    return p.type == pocket_type::CONTAINER && p.watertight;
} ) ) {
        std::list<item> consumed = crafter->consume_items( it, batch, filter );
        return consumed;
    }

    // Everything below only occurs for item components that are liquid containers
    std::function<bool( const item & )> empty_filter = [&filter]( const item & it ) {
        return ccb::domains::items::empty_container( it ) && filter( it );
    };
    std::function<bool( const item & )> map_filter = [crafter, &filter]( const item & candidate ) {
        return candidate.is_owned_by( *crafter, true ) && filter( candidate );
    };
    std::function<bool( const item & )> map_empty_filter =
    [crafter, &empty_filter]( const item & candidate ) {
        return candidate.is_owned_by( *crafter, true ) && empty_filter( candidate );
    };

    int real_count = ( it.comp.count > 0 ) ? it.comp.count * batch : std::abs( it.comp.count );
    std::list<item> ret;
    for( int i = 0; i < 2 && real_count > 0; i++ ) {
        if( it.use_from & usage_from::map ) {
            const tripoint_bub_ms &loc = crafter->pos_bub();
            for( int radius = 0; radius <= pickup_range && real_count > 0; radius++ ) {
                for( const tripoint_bub_ms &p : m.points_in_radius( loc, radius ) ) {
                    if( rl_dist( loc, p ) >= radius ) {
                        std::list<item> tmp = m.use_amount_square( p, it.comp.type, real_count,
                                              i == 0 ? map_empty_filter : map_filter );
                        ret.insert( ret.end(), tmp.begin(), tmp.end() );
                    }
                }
            }
        }
        if( it.use_from & usage_from::player && real_count > 0 ) {
            std::list<item> tmp = crafter->use_amount( it.comp.type, real_count,
                                  i == 0 ? empty_filter : filter );
            real_count -= tmp.size();
            ret.insert( ret.end(), tmp.begin(), tmp.end() );
        }
    }
    return ret;
}

static bool should_add_crafting_faults( Character *who, const recipe *rec )
{
    // Intentionally does not consider books helping.
    // Because ~~lazy implementation~~ book learning is no substitute for experience.
    if( rec->proficiency_skill_maluses( *who ) > 0.0f ) {
        return true;
    }
    return false;
}

namespace
{
std::vector<std::vector<step_tool_alloc>> build_craft_start_allocs(
        const recipe *rec, int batch_size,
        const std::vector<comp_selection<tool_comp>> &tool_selections,
        const std::vector<std::vector<step_tool_alloc>> &step_tool_allocs )
{
    // Build the per-step allocations the craft will carry.  A stepless recipe
    // collapses its whole-recipe tool selections into one implicit step.
    if( rec->has_steps() ) {
        return step_tool_allocs;
    }
    std::vector<step_tool_alloc> step0;
    step0.reserve( tool_selections.size() );
    for( const comp_selection<tool_comp> &sel : tool_selections ) {
        step_tool_alloc alloc;
        alloc.sel = sel;
        alloc.step_count_units = std::max( 0, sel.comp.count ) * std::max( batch_size, 1 );
        step0.push_back( alloc );
    }
    return { step0 };
}

std::optional<std::vector<std::vector<step_tool_alloc>>> debit_craft_probe_allocs(
    Character &crafter, const recipe *rec, int batch_size,
    const std::vector<std::vector<step_tool_alloc>> &start_allocs )
{
    // Run the start (bucket-0) tool debit on a probe before consuming components
    // so a charge shortfall aborts without losing them; the debited allocations
    // carry over to the real craft.
    item probe( rec, batch_size, item_components{}, std::vector<item_comp> {}, false,
                calendar::now( crafter.world() ) );
    ccb::domains::items::set_step_tool_allocs( probe, start_allocs );
    if( !ccb::domains::character::craft_consume_step_tools( crafter, probe ) ) {
        debugmsg( "start tool debit failed for craft %s", rec->ident().str() );
        return std::nullopt;
    }
    return ccb::domains::items::get_step_tool_allocs( probe );
}

void consume_craft_components(
    Character *crafter, map &here, int batch_size,
    const std::vector<comp_selection<item_comp>> &item_selections,
    const std::function<bool( const item & )> &filter, bool allow_unload,
    item_components &used, std::vector<item_comp> &comps_used )
{
    for( const auto &it : item_selections ) {
        std::list<item> tmp = sane_consume_items( it, crafter, here, batch_size, filter );
        for( item &tmp_it : tmp ) {
            if( allow_unload && craft_command::safe_to_unload_comp( tmp_it ) ) {
                item_location tmp_loc( *crafter, &tmp_it );
                unload_activity_actor::unload( *crafter, tmp_loc );
            }
        }
        for( item &it : tmp ) {
            used.add( it );
        }
    }

    for( const comp_selection<item_comp> &selection : item_selections ) {
        item_comp comp_used = selection.comp;
        comp_used.count *= batch_size;

        //Handle duplicate component requirement
        auto found_it = std::find_if( comps_used.begin(),
        comps_used.end(), [&comp_used]( const item_comp & c ) {
            return c.type == comp_used.type;
        } );
        if( found_it != comps_used.end() ) {
            item_comp &found_comp = *found_it;
            found_comp.count += comp_used.count;
        } else {
            comps_used.emplace_back( comp_used );
        }
    }
}

void apply_start_wield_disposition(
    Character &crafter, map &here, const item_source &start_weapon,
    const item_disposition &disposition )
{
    // The wielded item (or its container) may itself be a selected component.
    // Native crafting consumes components before freeing the hand for the
    // workpiece. Moving it earlier invalidates the selected material source.
    const item_location weapon = resolve_item_source( crafter, here, start_weapon );
    if( weapon && weapon == crafter.get_wielded_item() &&
        !execute_item_disposition( crafter, weapon, disposition ) ) {
        // A selected storage pocket can also have been consumed. Keep both
        // the weapon and workpiece; native placement falls back to ground.
        crafter.add_msg_if_player( _( "Your selected storage is no longer available.  "
                                      "You put the in-progress craft down to work on it." ) );
    }
}

bool validate_craft_preview_placement(
    Character &crafter, const item &preview, const std::optional<tripoint_bub_ms> &loc,
    const std::optional<craft_placement> &placement, bool always_on_ground,
    bool crafter_is_u, bool allow_spoilage, const char *spoilage_msg )
{
    if( placement ? !can_place_selected_craft( crafter, preview, loc, always_on_ground, *placement ) :
        !can_place_craft( crafter, preview, loc, always_on_ground ) ) {
        crafter.add_msg_if_player( _( "There is not enough room to place the in-progress craft.  "
                                      "Try a smaller batch or clear space nearby.  "
                                      "No components or tool charges have been consumed." ) );
        return false;
    }
    if( spoilage_msg != nullptr ) {
        if( placement ) {
            if( !allow_spoilage ) {
                return false;
            }
        } else if( crafter_is_u ) {
            const ccb::protocol::ChoiceAnswer *const spoilage_ans = ccb::sim::ChoiceSession::query_active(
                        crafter.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "craft_command::spoilage_after", spoilage_msg ) );
            if( !spoilage_ans || spoilage_ans->cancelled || !spoilage_ans->confirmed ) {
                return false;
            }
        }
    }
    return true;
}
} // namespace

item craft_command::create_in_progress_craft()
{
    // Use up the components and tools
    item_components used;
    std::vector<item_comp> comps_used;
    if( crafter->has_trait( trait_DEBUG_HS ) ) {
        item new_craft( rec, batch_size, used, comps_used, false,
                        calendar::now( crafter->world() ) );
        ccb::domains::items::set_tools_to_continue( new_craft, true );
        ccb::domains::items::set_next_failure_point( new_craft, *crafter );
        new_craft.set_owner( *crafter );
        return new_craft;
    }
    if( empty() ) {
        debugmsg( "Warning: attempted to consume items from an empty craft_command" );
        return item();
    }
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( crafter->pos_bub(), pickup_range, crafter );
    if( !check_item_components_missing( map_inv ).empty() ) {
        debugmsg( "Aborting crafting: couldn't find cached components" );
        return item();
    }

    const auto filter = rec->get_component_filter( flags );
    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    const time_point now = calendar::now( wr );
    const bool crafter_is_u = wr != nullptr && wr->primary_avatar() != nullptr &&
                              crafter == &wr->u();
    if( !placement && crafter_is_u && !continue_prompt_liquids( filter ) ) {
        return item();
    }

    std::optional<item_components> preview_used =
        ccb::domains::character::preview_crafting_components(
            *( crafter ), item_selections, batch_size, filter );
    if( !preview_used ) {
        debugmsg( "Aborting crafting: couldn't preview selected components" );
        return item();
    }
    const item preview( rec, batch_size, *preview_used, std::vector<item_comp> {}, false, now );
    if( !validate_craft_preview_placement(
            *crafter, preview, loc, placement, always_start_on_ground(),
            crafter_is_u, allow_spoilage, spoilage_warning( preview ) ) ) {
        return item();
    }

    std::vector<std::vector<step_tool_alloc>> start_allocs =
            build_craft_start_allocs( rec, batch_size, tool_selections, step_tool_allocs );
    std::optional<std::vector<std::vector<step_tool_alloc>>> debited_allocs =
        debit_craft_probe_allocs( *crafter, rec, batch_size, start_allocs );
    if( !debited_allocs ) {
        return item();
    }
    start_allocs = std::move( *debited_allocs );

    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    consume_craft_components( crafter, here, batch_size, item_selections, filter, !is_owned_start(),
                              used, comps_used );

    item new_craft( rec, batch_size, used, comps_used, should_add_crafting_faults( crafter, rec ),
                    now );
    if( is_owned_start() ) {
        ccb::domains::items::get_craft_results( new_craft ).owner_selects_destination = true;
        ccb::domains::items::get_craft_results( new_craft ).components_pending = true;
    }
    ccb::domains::items::set_step_tool_allocs( new_craft,  start_allocs );
    ccb::domains::items::set_tools_to_continue( new_craft,  true );
    ccb::domains::items::set_next_failure_point( new_craft,  *crafter );
    new_craft.set_owner( *crafter );

    if( placement == craft_placement::wield && disposition ) {
        apply_start_wield_disposition( *crafter, here, start_weapon, *disposition );
    }
    return new_craft;
}

skill_id craft_command::get_skill_id()
{
    return rec->skill_used;
}

std::vector<comp_selection<item_comp>> craft_command::check_item_components_missing(
                                        const read_only_visitable &map_inv ) const
{
    std::vector<comp_selection<item_comp>> missing;

    const auto filter = rec->get_component_filter( flags );

    for( const auto &item_sel : item_selections ) {
        itype_id type = item_sel.comp.type;
        const item_comp component = item_sel.comp;
        const int count = component.count > 0 ? component.count * batch_size : std::abs( component.count );

        if( item::count_by_charges( type ) && count > 0 ) {
            switch( item_sel.use_from ) {
                case usage_from::player:
                    if( !crafter->has_charges( type, count, filter ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::map:
                    if( !map_inv.has_charges( type, count, filter ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::both:
                    if( !( crafter->charges_of( type, INT_MAX, filter ) +
                           map_inv.charges_of( type, INT_MAX, filter ) >= count ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::none:
                case usage_from::cancel:
                case usage_from::num_usages_from:
                    break;
            }
        } else {
            // Counting by units, not charges.
            switch( item_sel.use_from ) {
                case usage_from::player:
                    if( !crafter->has_amount( type, count, false, filter ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::map:
                    if( !map_inv.has_components( type, count, filter ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::both:
                    if( !( crafter->amount_of( type, false, std::numeric_limits<int>::max(), filter ) +
                           map_inv.amount_of( type, false, std::numeric_limits<int>::max(), filter ) >= count ) ) {
                        missing.push_back( item_sel );
                    }
                    break;
                case usage_from::none:
                case usage_from::cancel:
                case usage_from::num_usages_from:
                    break;
            }
        }
    }

    return missing;
}

std::vector<comp_selection<tool_comp>> craft_command::check_tool_components_missing(
                                        const read_only_visitable &map_inv ) const
{
    std::vector<comp_selection<tool_comp>> missing;

    // Step recipes store their tools per step; a root tool repeats across steps
    // with the same selection, so check each distinct selection once.  Stepless
    // recipes carry the flat whole-recipe selection list.
    std::vector<comp_selection<tool_comp>> to_check;
    if( rec->has_steps() ) {
        for( const std::vector<step_tool_alloc> &step_allocs : step_tool_allocs ) {
            for( const step_tool_alloc &a : step_allocs ) {
                const bool seen = std::any_of( to_check.begin(), to_check.end(),
                [&a]( const comp_selection<tool_comp> &s ) {
                    return s.comp.type == a.sel.comp.type && s.comp.count == a.sel.comp.count &&
                           s.use_from == a.sel.use_from;
                } );
                if( !seen ) {
                    to_check.push_back( a.sel );
                }
            }
        }
    } else {
        to_check = tool_selections;
    }

    for( const auto &tool_sel : to_check ) {
        itype_id type = tool_sel.comp.type;
        if( tool_sel.comp.count > 0 ) {
            const int count = tool_sel.comp.count * batch_size;
            switch( tool_sel.use_from ) {
                case usage_from::player:
                    if( !crafter->has_charges( type, count ) ) {
                        missing.push_back( tool_sel );
                    }
                    break;
                case usage_from::map:
                    if( !map_inv.has_charges( type, count ) ) {
                        missing.push_back( tool_sel );
                    }
                    break;
                case usage_from::both:
                    if( !crafter->crafting_inventory().has_charges( type, count ) ) {
                        missing.push_back( tool_sel );
                    }
                    break;
                case usage_from::none:
                case usage_from::cancel:
                case usage_from::num_usages_from:
                    break;
            }
        } else if( !crafter->has_amount( type, 1 ) && !map_inv.has_tools( type, 1 ) ) {
            missing.push_back( tool_sel );
        }
    }

    return missing;
}
