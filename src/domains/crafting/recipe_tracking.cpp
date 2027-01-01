#include "domains/crafting/recipe_tracking.h"

#include <algorithm>
#include <functional>
#include <set>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/flag.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/itype.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::crafting
{

namespace
{

constexpr units::mass max_tracked_autopickup_mass = 8_kilogram;
constexpr units::volume max_tracked_autopickup_volume = 12_liter;

bool is_valid_tracked_entry( const tracked_recipe_entry &entry )
{
    return !entry.recipe.is_null() && entry.recipe.is_valid() && entry.batch_size > 0 &&
           !entry.recipe->is_nested();
}

bool comp_group_satisfied( const std::vector<item_comp> &comp_list,
                           const Character &who, const temp_crafting_inventory &inv,
                           const std::function<bool( const item & )> &filter, int batch )
{
    return std::any_of( comp_list.begin(), comp_list.end(), [&]( const item_comp & alt ) {
        return alt.has( &who, inv, filter, batch );
    } );
}

bool tool_group_satisfied( const std::vector<tool_comp> &tool_list, const Character &who,
                           const temp_crafting_inventory &inv, int batch )
{
    return std::any_of( tool_list.begin(), tool_list.end(), [&]( const tool_comp & tc ) {
        return tc.has( &who, inv, return_true<item>, batch );
    } );
}

bool quality_group_satisfied( const std::vector<quality_requirement> &qual_list,
                              const Character &who, const temp_crafting_inventory &inv )
{
    return std::any_of( qual_list.begin(), qual_list.end(), [&]( const quality_requirement & qr ) {
        return qr.has( &who, inv, return_true<item>, 1 );
    } );
}

int existing_component_count( const temp_crafting_inventory &inv, const itype_id &type,
                              bool by_charges, int limit,
                              const std::function<bool( const item & )> &filter )
{
    return by_charges ? inv.charges_of( type, limit, filter )
           : inv.amount_of( type, false, limit, filter );
}

std::function<bool( const item & )> make_trackable_component_filter(
    const recipe &rec, const std::function<bool( const item & )> &usable_filter )
{
    const item result( rec.result() );
    const bool forbids_rotten =
        result.is_food() && !ccb::domains::items::goes_bad( result ) &&
        !rec.has_flag( "ALLOW_ROTTEN" );
    const bool forbids_frozen =
        ccb::domains::items::has_temperature( result ) && !rec.hot_result();
    const bool need_full_mag = rec.has_flag( "NEED_FULL_MAGAZINE" );

    return [usable_filter, forbids_rotten, forbids_frozen,
                   need_full_mag]( const item & component ) {
        if( !component.is_filthy() ) {
            return usable_filter( component );
        }
        if( component.has_flag( flag_NO_CLEAN ) ) {
            return false;
        }
        if( !ccb::domains::items::allow_crafting_component( component ) &&
            !component.count_by_charges() ) {
            return false;
        }
        if( forbids_rotten && ccb::domains::items::rotten( component ) ) {
            return false;
        }
        if( forbids_frozen && component.has_flag( flag_FROZEN ) &&
            !component.has_flag( flag_EDIBLE_FROZEN ) ) {
            return false;
        }
        if( need_full_mag && component.is_magazine() ) {
            if( component.ammo_remaining() == 0 ) {
                return false;
            }
            const int cap = ccb::domains::items::ammo_capacity(
                                component, ccb::domains::items::ammo_data( component )->ammo->type,
                                false, component.runtime_state().world );
            if( component.ammo_remaining() < cap ) {
                return false;
            }
        }
        return true;
    };
}

int candidate_tracked_component_deficit(
    const Character &who, const temp_crafting_inventory &inv,
    const item &candidate, bool require_autopickup )
{
    const auto &tracked = get_tracked_recipes( who );
    if( tracked.empty() ) {
        return 0;
    }

    const bool candidate_filthy = candidate.is_filthy();
    int total_required = 0;
    std::vector<std::function<bool( const item & )>> active_filters;

    for( const tracked_recipe_entry &entry : tracked ) {
        if( ( require_autopickup && !entry.auto_pickup ) || !is_valid_tracked_entry( entry ) ) {
            continue;
        }
        const recipe &rec = entry.recipe.obj();
        const requirement_data &req = rec.simple_requirements();
        const auto usable_filter = rec.get_component_filter();
        const auto check_filter = candidate_filthy
                                  ? make_trackable_component_filter( rec, usable_filter )
                                  : usable_filter;
        if( !check_filter( candidate ) ) {
            continue;
        }
        for( const std::vector<item_comp> &comp_list : req.get_components() ) {
            if( comp_list.empty() ||
                comp_group_satisfied( comp_list, who, inv, usable_filter, entry.batch_size ) ) {
                continue;
            }
            if( candidate_filthy &&
            std::any_of( comp_list.begin(), comp_list.end(), [&]( const item_comp & alt ) {
            return alt.type != candidate.typeId() &&
                       alt.has( &who, inv, check_filter, entry.batch_size );
            } ) ) {
                continue;
            }
            for( const item_comp &ic : comp_list ) {
                if( candidate.typeId() == ic.type ) {
                    total_required += ic.count * entry.batch_size;
                    active_filters.push_back( check_filter );
                    break;
                }
            }
        }
    }

    if( total_required <= 0 ) {
        return 0;
    }
    const auto combined_filter = [&active_filters]( const item & owned ) {
        return std::any_of( active_filters.begin(), active_filters.end(),
        [&owned]( const std::function<bool( const item & )> &f ) {
            return f( owned );
        } );
    };
    const int have = existing_component_count(
                         inv, candidate.typeId(), candidate.count_by_charges(),
                         total_required, combined_filter );
    return std::max( 0, total_required - have );
}

bool candidate_helps_recipe_tools_or_qualities(
    const requirement_data &req, const Character &who, const temp_crafting_inventory &inv,
    const item &candidate, int batch, int &charge_need_out, bool &discrete_need_out )
{
    bool matched = false;
    for( const std::vector<tool_comp> &tool_list : req.get_tools() ) {
        if( tool_list.empty() || tool_group_satisfied( tool_list, who, inv, batch ) ) {
            continue;
        }
        for( const tool_comp &tc : tool_list ) {
            if( candidate.typeId() != tc.type ) {
                continue;
            }
            if( candidate.count_by_charges() && tc.count > 0 ) {
                const int req_charges = tc.count * batch;
                const int have = inv.charges_of( tc.type, req_charges );
                if( req_charges > have ) {
                    charge_need_out += ( req_charges - have );
                    matched = true;
                }
            } else if( inv.amount_of( tc.type, false, 1 ) == 0 ) {
                discrete_need_out = true;
                matched = true;
            } else if( tc.count > 0 ) {
                temp_crafting_inventory probe( inv );
                probe.add_item_copy( candidate );
                if( tc.has( &who, probe, return_true<item>, batch ) ) {
                    discrete_need_out = true;
                    matched = true;
                }
            }
        }
    }

    if( discrete_need_out ) {
        return true;
    }

    for( const std::vector<quality_requirement> &qual_list : req.get_qualities() ) {
        if( qual_list.empty() || quality_group_satisfied( qual_list, who, inv ) ) {
            continue;
        }
        for( const quality_requirement &qr : qual_list ) {
            if( provider_quality_level( candidate, qr.type, &who, false ) >= qr.level ) {
                discrete_need_out = true;
                return true;
            }
        }
    }
    return matched;
}

int clamp_charges_to_safety_caps( const item &candidate, int wanted_charges )
{
    if( wanted_charges <= 0 ) {
        return 0;
    }
    item unit_probe( candidate );
    unit_probe.charges = 1;
    const units::mass unit_mass = unit_probe.weight();
    const units::volume unit_vol = unit_probe.volume();
    if( unit_mass > max_tracked_autopickup_mass || unit_vol > max_tracked_autopickup_volume ) {
        return 0;
    }
    int capped = std::min( wanted_charges, std::max( 1, candidate.charges ) );
    if( unit_mass > 0_gram ) {
        capped = std::min<int>( capped, max_tracked_autopickup_mass / unit_mass );
    }
    if( unit_vol > 0_ml ) {
        capped = std::min<int>( capped, max_tracked_autopickup_volume / unit_vol );
    }
    return std::max( 0, capped );
}

} // namespace

const std::vector<tracked_recipe_entry> &get_tracked_recipes( const Character &who )
{
    static const std::vector<tracked_recipe_entry> empty;
    const auto *ps = ccb::domains::character::player_session_ptr( who );
    return ps != nullptr ? ps->tracked_recipes : empty;
}

const tracked_recipe_entry *find_tracked_recipe( const Character &who, const recipe_id &rec )
{
    const auto &list = get_tracked_recipes( who );
    const auto it = std::find_if( list.begin(), list.end(), [&]( const tracked_recipe_entry & e ) {
        return e.recipe == rec;
    } );
    return it != list.end() ? &*it : nullptr;
}

bool is_recipe_tracked( const Character &who, const recipe_id &rec )
{
    return find_tracked_recipe( who, rec ) != nullptr;
}

bool has_tracked_recipes( const Character &who )
{
    const auto &list = get_tracked_recipes( who );
    return std::any_of( list.begin(), list.end(), is_valid_tracked_entry );
}

bool has_autopickup_tracked_recipes( const Character &who )
{
    const auto &list = get_tracked_recipes( who );
    return std::any_of( list.begin(), list.end(), []( const tracked_recipe_entry & e ) {
        return e.auto_pickup && is_valid_tracked_entry( e );
    } );
}

void track_recipe( Character &who, const recipe_id &rec, int batch_size, bool auto_pickup )
{
    if( rec.is_null() || !rec.is_valid() || rec->is_nested() ) {
        return;
    }
    const int clamped_batch = std::max( 1, batch_size );
    auto &list = ccb::domains::character::player_session( who ).tracked_recipes;
    for( tracked_recipe_entry &entry : list ) {
        if( entry.recipe == rec ) {
            entry.batch_size = clamped_batch;
            entry.auto_pickup = auto_pickup;
            return;
        }
    }
    list.push_back( tracked_recipe_entry{ rec, clamped_batch, auto_pickup } );
}

bool untrack_recipe( Character &who, const recipe_id &rec )
{
    auto *ps = ccb::domains::character::player_session_ptr( who );
    if( ps == nullptr ) {
        return false;
    }
    auto &list = ps->tracked_recipes;
    const auto old_size = list.size();
    list.erase( std::remove_if( list.begin(), list.end(), [&]( const tracked_recipe_entry & e ) {
        return e.recipe == rec;
    } ), list.end() );
    return list.size() != old_size;
}

bool toggle_tracked_recipe_autopickup( Character &who, const recipe_id &rec )
{
    auto &list = ccb::domains::character::player_session( who ).tracked_recipes;
    for( tracked_recipe_entry &entry : list ) {
        if( entry.recipe == rec ) {
            entry.auto_pickup = !entry.auto_pickup;
            return entry.auto_pickup;
        }
    }
    track_recipe( who, rec, 1, false );
    return false;
}

void clear_tracked_recipes( Character &who )
{
    if( auto *ps = ccb::domains::character::player_session_ptr( who ) ) {
        ps->tracked_recipes.clear();
    }
}

void on_recipe_crafted( Character &who, const recipe_id &rec, int crafted_batches )
{
    auto *ps = ccb::domains::character::player_session_ptr( who );
    if( ps == nullptr || ps->tracked_recipes.empty() ) {
        return;
    }
    const int delta = std::max( 1, crafted_batches );
    for( auto it = ps->tracked_recipes.begin(); it != ps->tracked_recipes.end(); ++it ) {
        if( it->recipe != rec ) {
            continue;
        }
        it->batch_size -= delta;
        if( it->batch_size <= 0 ) {
            ps->tracked_recipes.erase( it );
            if( who.world() != nullptr && &who == &who.world()->player() && rec.is_valid() ) {
                ccb::sim::messages::push(
                    who.world(), m_good,
                    _( "Completed tracked recipe: %s. Material tracking cleared." ),
                    rec->result_name( false, who.world() ) );
            }
        }
        return;
    }
}

bool item_matches_tracked_recipes( const Character &who,
                                   const temp_crafting_inventory &carried_inv,
                                   const item &candidate )
{
    if( candidate.is_craft() || candidate.is_corpse() ) {
        return false;
    }
    const auto &tracked = get_tracked_recipes( who );
    if( tracked.empty() ) {
        return false;
    }
    for( const tracked_recipe_entry &entry : tracked ) {
        if( !is_valid_tracked_entry( entry ) ) {
            continue;
        }
        const recipe &rec = entry.recipe.obj();
        int tool_charges = 0;
        bool discrete_tool = false;
        if( candidate_helps_recipe_tools_or_qualities(
                rec.simple_requirements(), who, carried_inv, candidate,
                entry.batch_size, tool_charges, discrete_tool ) &&
            ( discrete_tool || tool_charges > 0 ) ) {
            return true;
        }
    }
    return candidate_tracked_component_deficit( who, carried_inv, candidate, false ) > 0;
}

int tracked_autopickup_quantity( const Character &who,
                                 const temp_crafting_inventory &working_inv,
                                 const item &candidate )
{
    if( candidate.is_craft() || candidate.is_corpse() ||
        candidate.made_of( phase_id::LIQUID ) ||
        candidate.made_of_from_type( phase_id::LIQUID ) ||
        candidate.has_flag( flag_ZERO_WEIGHT ) || candidate.has_flag( flag_NO_DROP ) ||
        candidate.has_flag( flag_PSEUDO ) ) {
        return 0;
    }
    if( !candidate.count_by_charges() &&
        ( candidate.weight() > max_tracked_autopickup_mass ||
          candidate.volume() > max_tracked_autopickup_volume ) ) {
        return 0;
    }

    const auto &tracked = get_tracked_recipes( who );
    if( tracked.empty() ) {
        return 0;
    }

    int total_tool_charges_deficit = 0;
    bool need_discrete_tool = false;

    for( const tracked_recipe_entry &entry : tracked ) {
        if( !entry.auto_pickup || !is_valid_tracked_entry( entry ) ) {
            continue;
        }
        const recipe &rec = entry.recipe.obj();
        candidate_helps_recipe_tools_or_qualities(
            rec.simple_requirements(), who, working_inv, candidate, entry.batch_size,
            total_tool_charges_deficit, need_discrete_tool );
    }

    const int comp_deficit =
        candidate_tracked_component_deficit( who, working_inv, candidate, true );

    if( candidate.count_by_charges() ) {
        const int wanted = comp_deficit + total_tool_charges_deficit;
        return clamp_charges_to_safety_caps( candidate, wanted );
    }
    return ( comp_deficit > 0 || need_discrete_tool ) ? 1 : 0;
}

std::vector<itype_id> collect_unsatisfied_recipe_items(
    const recipe &rec, const Character &crafter,
    const temp_crafting_inventory &crafting_inv, int batch_size )
{
    const int batch = std::max( 1, batch_size );
    const requirement_data &req = rec.simple_requirements();
    const auto filter = rec.get_component_filter();
    std::vector<itype_id> out;
    std::set<itype_id> seen;

    for( const std::vector<item_comp> &comp_list : req.get_components() ) {
        if( comp_list.empty() ||
            comp_group_satisfied( comp_list, crafter, crafting_inv, filter, batch ) ) {
            continue;
        }
        for( const item_comp &ic : comp_list ) {
            if( seen.insert( ic.type ).second ) {
                out.push_back( ic.type );
            }
        }
    }
    for( const std::vector<tool_comp> &tool_list : req.get_tools() ) {
        if( tool_list.empty() || tool_group_satisfied( tool_list, crafter, crafting_inv, batch ) ) {
            continue;
        }
        for( const tool_comp &tc : tool_list ) {
            if( seen.insert( tc.type ).second ) {
                out.push_back( tc.type );
            }
        }
    }
    return out;
}

std::vector<itype_id> collect_all_recipe_items( const recipe &rec )
{
    const requirement_data &req = rec.simple_requirements();
    std::vector<itype_id> out;
    std::set<itype_id> seen;
    for( const std::vector<item_comp> &comp_list : req.get_components() ) {
        for( const item_comp &ic : comp_list ) {
            if( seen.insert( ic.type ).second ) {
                out.push_back( ic.type );
            }
        }
    }
    for( const std::vector<tool_comp> &tool_list : req.get_tools() ) {
        for( const tool_comp &tc : tool_list ) {
            if( seen.insert( tc.type ).second ) {
                out.push_back( tc.type );
            }
        }
    }
    return out;
}

} // namespace ccb::domains::crafting
