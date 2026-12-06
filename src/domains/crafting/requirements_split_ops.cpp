#include "domains/crafting/requirements.h"

#include "domains/crafting/crafting.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stack>
#include <unordered_map>
#include <unordered_set>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/requirements_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/inventory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_UPS( "UPS" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

bool requirement_data::can_make_with_inventory( const Character *actor,
        const temp_crafting_inventory &crafting_inv,
        const std::function<bool( const item & )> &filter, int batch, craft_flags flags,
        bool restrict_volume ) const
{
    // Debug hammerspace belongs to a character, so a query with no actor has none.
    if( actor != nullptr && actor->has_trait( trait_DEBUG_HS ) ) {
        return true;
    }

    bool retval = true;
    const bool stop_on_failure = ( flags & craft_flags::stop_on_failure ) != craft_flags::none;
    // Requirement displays need every availability status.  Boolean previews
    // can stop as soon as one required group is unavailable.
    if( !has_comps( actor, crafting_inv, qualities, return_true<item>, 1, flags ) ) {
        if( stop_on_failure ) {
            return false;
        }
        retval = false;
    }
    if( !has_comps( actor, crafting_inv, tools, return_true<item>, batch, flags ) ) {
        if( stop_on_failure ) {
            return false;
        }
        retval = false;
    }
    if( !has_comps( actor, crafting_inv, components, filter, batch, flags ) ) {
        if( stop_on_failure ) {
            return false;
        }
        retval = false;
    }
    if( !check_enough_materials( actor, crafting_inv, filter, batch, restrict_volume ) ) {
        retval = false;
    }
    return retval;
}

template<typename T>
bool requirement_data::has_comps( const Character *actor,
                                  const temp_crafting_inventory &crafting_inv,
                                  const std::vector< std::vector<T> > &vec,
                                  const std::function<bool( const item & )> &filter,
                                  int batch, craft_flags flags )
{
    bool retval = true;
    int total_UPS_charges_used = 0;
    for( const std::vector<T> &set_of_tools : vec ) {
        bool has_tool_in_set = false;
        int UPS_charges_used = std::numeric_limits<int>::max();
        const std::function<void( int )> use_ups = [ &UPS_charges_used ]( int charges ) {
            UPS_charges_used = std::min( UPS_charges_used, charges );
        };

        for( const T &tool : set_of_tools ) {
            if( tool.has( actor, crafting_inv, filter, batch, flags, use_ups ) ) {
                tool.available = available_status::a_true;
            } else {
                // Trying to track down why the crafting tests are failing?
                // Uncomment the below to see the group of requirements that are lacking satisfaction
                // Add a printf("\n") to the loop above this to separate different groups onto a separate line
                // printf( "T: %s ", tool.type.str().c_str() );
                tool.available = available_status::a_false;
            }
            has_tool_in_set = has_tool_in_set || tool.available == available_status::a_true;
        }
        if( !has_tool_in_set ) {
            if( ( flags & craft_flags::stop_on_failure ) != craft_flags::none ) {
                return false;
            }
            retval = false;
        }
        if( UPS_charges_used != std::numeric_limits<int>::max() ) {
            total_UPS_charges_used += UPS_charges_used;
        }
    }

    if( total_UPS_charges_used > 0 &&
        total_UPS_charges_used > crafting_inv.charges_of( itype_UPS ) ) {
        return false;
    }
    return retval;
}

bool quality_requirement::has(
    const Character *actor,
    const temp_crafting_inventory &crafting_inv, const std::function<bool( const item & )> &, int,
    craft_flags, const std::function<void( int )> & ) const
{
    if( actor != nullptr && actor->has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    // Intrinsic only: has_quality also walks the actor's items, which crafting_inv has
    // already filtered.  A disjunction rather than a sum of the two counts, since a pseudo
    // item is reachable from both sides and would be counted twice.
    return ( actor != nullptr && ccb::domains::character::has_intrinsic_quality( *(actor),  type, level, count ) ) ||
           crafting_inv.has_provider_quality( type, level, count, actor );
}

nc_color quality_requirement::get_color( const Character *actor, bool has_one,
        const temp_crafting_inventory &,
        const std::function<bool( const item & )> &, int ) const
{
    if( ( actor != nullptr && actor->has_trait( trait_DEBUG_HS ) ) ||
        available == available_status::a_true ) {
        return c_green;
    }
    return has_one ? c_dark_gray : c_red;
}

bool tool_comp::has(
    const Character *actor, const temp_crafting_inventory &crafting_inv,
    const std::function<bool( const item & )> &filter,
    int batch,
    craft_flags flags, const std::function<void( int )> &visitor ) const
{
    if( actor != nullptr && actor->has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    if( !by_charges() ) {
        return crafting_inv.has_tools( type, std::abs( count ), filter );
    } else {
        int charges_required = count * batch * item::find_type( type )->charge_factor();

        // The `type->tool` check excludes items counted by charge used as tools,
        // such as water purification tablets.
        if( ( flags & craft_flags::start_only ) != craft_flags::none && type->tool ) {
            // See Character::craft_consume_tools. In theory only
            // `charges_required / 20 + charges_required % 20` charges are
            // consumed during the first 5% progress, however that equation
            // sometimes decreases when the batch size increases, so we take
            // the largest remainder value 19 to make this function return
            // false consistently for large batch sizes.
            charges_required = std::min( charges_required, charges_required / 20 + 19 );
        }

        int charges_found = crafting_inv.charges_of( type, charges_required, filter, visitor );
        return charges_found == charges_required;
    }
}

nc_color tool_comp::get_color( const Character *actor, bool has_one,
                               const temp_crafting_inventory &crafting_inv,
                               const std::function<bool( const item & )> &filter, int batch ) const
{
    if( available == available_status::a_insufficient ) {
        return c_brown;
    } else if( has( actor, crafting_inv, filter, batch ) ) {
        return c_green;
    }
    return has_one ? c_dark_gray : c_red;
}

bool item_comp::has(
    const Character *actor, const temp_crafting_inventory &crafting_inv,
    const std::function<bool( const item & )> &filter,
    int batch,
    craft_flags, const std::function<void( int )> & ) const
{
    if( actor != nullptr && actor->has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    const int cnt = std::abs( count ) * batch;
    if( item::count_by_charges( type ) ) {
        return crafting_inv.has_charges( type, cnt, filter );
    } else {
        return crafting_inv.has_components( type, cnt, filter );
    }
}

nc_color item_comp::get_color( const Character *actor, bool has_one,
                               const temp_crafting_inventory &crafting_inv,
                               const std::function<bool( const item & )> &filter, int batch ) const
{
    if( available == available_status::a_insufficient ) {
        return c_brown;
    } else if( has( actor, crafting_inv, filter, batch ) ) {
        // Will use non-empty liquid container
        if( std::any_of( type->pockets.begin(), type->pockets.end(), []( const pocket_data & d ) {
        return d.type == pocket_type::CONTAINER && d.watertight;
    } ) &&  crafting_inv.must_use_liq_container( type, count * batch ) ) {
            return c_magenta;
        }
        if( crafting_inv.must_use_hallu_poison( type, count * batch ) ) {
            return c_magenta;
        }
        // Will use favorited component
        if( !has( actor, crafting_inv, [&filter]( const item & it ) {
        return filter( it ) && !it.is_favorite;
        }, batch ) ) {
            return c_pink;
        }
        // Component is OK
        return c_green;
    }
    return has_one ? c_dark_gray  : c_red;
}

template<typename T, typename ID>
const T *requirement_data::find_by_type( const std::vector< std::vector<T> > &vec,
        const ID &type )
{
    for( const auto &list : vec ) {
        for( const auto &comp : list ) {
            if( comp.type == type ) {
                return &comp;
            }
        }
    }
    return nullptr;
}

bool requirement_data::check_enough_materials( const Character *actor,
        const temp_crafting_inventory &crafting_inv,
        const std::function<bool( const item & )> &filter, int batch, bool restrict_volume ) const
{
    bool retval = true;
    units::volume total_component_volume = 0_ml;
    for( const auto &component_choices : components ) {
        bool atleast_one_available = false;
        units::volume max_volume_of_this_comp_choice = 0_ml;
        for( const item_comp &comp : component_choices ) {
            if( check_enough_materials( actor, comp, crafting_inv, filter, batch ) ) {
                // we need different calculations depending on whether or not the item uses charges...
                const double relative_amount = comp.type->count_by_charges() ?
                                               static_cast<double>( comp.count ) / static_cast<double>( comp.type->stack_size ) : comp.count;
                const units::volume comp_volume = comp.type->volume * relative_amount * batch;
                // the worst case scenario is used to tally volume
                max_volume_of_this_comp_choice = std::max( max_volume_of_this_comp_choice, comp_volume );
                atleast_one_available = true;
            }
        }
        total_component_volume += max_volume_of_this_comp_choice;
        if( !atleast_one_available ) {
            retval = false;
        }
    }

    // This will be the volume of the resulting in-progress craft item (see item::volume), so we don't want to exceed it.
    // TODO: Feedback? Some sort of indicator to the player that resulting volume is why it can't be crafted
    if( restrict_volume && total_component_volume > default_tile_volume ) {
        retval = false;
    }

    return retval;
}

bool requirement_data::check_enough_materials( const Character *actor, const item_comp &comp,
        const temp_crafting_inventory &crafting_inv,
        const std::function<bool( const item & )> &filter, int batch ) const
{
    if( comp.available != available_status::a_true ) {
        return false;
    }
    const int cnt = std::abs( comp.count ) * batch;
    const tool_comp *tq = find_by_type( tools, comp.type );
    if( tq != nullptr && tq->available == available_status::a_true ) {
        // The very same item type is also needed as tool!
        // Use charges of it, or use it by count?
        const int tc = tq->by_charges() ? 1 : std::abs( tq->count );
        // Check for components + tool count. Check item amount (excludes
        // pseudo items) and tool amount (includes pseudo items)
        // Imagine: required = 1 welder (component) + 1 welder (tool),
        // available = 1 welder (real item), 1 welding rig (creates
        // a pseudo welder item). has_components(welder,2) returns false
        // as there is only one real welder available, but has_tools(welder,2)
        // returns true.
        // Keep in mind that both requirements (tool+component) are checked
        // before this. That assures that one real item is actually available,
        // two welding rigs (and no real welder) would make this component
        // non-available even before this function is called.
        // Only ammo and (some) food is counted by charges, both are unlikely
        // to appear as tool, but it's possible /-:
        const item_comp i_tmp( comp.type, cnt + tc );
        const tool_comp t_tmp( comp.type, -( cnt + tc ) ); // not by charges!
        // batch factor is explicitly 1, because it's already included in the count.
        if( !i_tmp.has( actor, crafting_inv, filter, 1 ) &&
            !t_tmp.has( actor, crafting_inv, filter, 1 ) ) {
            comp.available = available_status::a_insufficient;
        }
    }
    const itype *it = item::find_type( comp.type );
    for( const auto &ql : it->qualities ) {
        const quality_requirement *qr = find_by_type( qualities, ql.first );
        if( qr == nullptr || qr->level > ql.second.level ) {
            continue;
        }
        // This item can be used for the quality requirement, same as above for specific
        // tools applies.
        // One provider outliving the craft is a question about items: the stack a component
        // comes out of survives losing a charge, so what counts is how many rocks there are
        // rather than how many stacks.  Two is a question about stacks, since two tools at
        // once means two separate items.  `cnt` rather than the bare count, since a batch
        // eats its component once per unit.
        const quality_count mode = qr->count == 1
                                   ? quality_count::units
                                   : quality_count::providers;
        if( !crafting_inv.has_provider_quality( qr->type, qr->level, qr->count + cnt, actor,
                                                mode ) ) {
            comp.available = available_status::a_insufficient;
        }
    }
    return comp.available == available_status::a_true;
}

template <typename T>
static bool apply_blacklist( std::vector<std::vector<T>> &vec, const itype_id &id )
{
    // remove all instances of @id type from each of the options
    for( auto &opts : vec ) {
        opts.erase( std::remove_if( opts.begin(), opts.end(), [&id]( const T & e ) {
            return e.type == id;
        } ), opts.end() );
    }

    // did we remove the last instance of an option group?
    const bool blacklisted = std::any_of( vec.begin(), vec.end(), []( const std::vector<T> &e ) {
        return e.empty();
    } );

    // if an option group is left empty then it can be removed
    vec.erase( std::remove_if( vec.begin(), vec.end(), []( const std::vector<T> &e ) {
        return e.empty();
    } ), vec.end() );

    return blacklisted;
}

void requirement_data::blacklist_item( const itype_id &id )
{
    blacklisted |= apply_blacklist( tools, id );
    blacklisted |= apply_blacklist( components, id );
}

template <typename T>
static void apply_replacements( std::vector<std::vector<T>> &vec,
                                const std::unordered_map<itype_id, itype_id> &replacements )
{
    for( std::vector<T> &opts : vec ) {
        for( typename std::vector<T>::iterator iiter = opts.begin(); iiter != opts.end(); ) {
            auto riter = replacements.find( iiter->type );
            if( riter != replacements.end() ) {
                itype_id to_id = riter->second;
                // Replace an item or outright remove it if its replacement
                // is already present in the vector, to prevent duplicates
                bool has_duplicates = std::count_if( opts.cbegin(), opts.cend(), [&to_id]( const T & item ) {
                    return item.type == to_id;
                } ) != 0;
                if( has_duplicates ) {
                    iiter = opts.erase( iiter );
                    continue;
                } else {
                    iiter->type = to_id;
                }
            }
            ++iiter;
        }
    }
}

void requirement_data::replace_items( const std::unordered_map<itype_id, itype_id> &replacements )
{
    apply_replacements( tools, replacements );
    apply_replacements( components, replacements );
}

const std::string &requirement_data::display_name() const
{
    static const std::string empty;
    return name_.empty() ? empty : name_.translated();
}

bool requirement_data::has_display_name() const
{
    return !name_.empty();
}

const requirement_data::alter_tool_comp_vector &requirement_data::get_tools() const
{
    return tools;
}

const requirement_data::alter_quali_req_vector &requirement_data::get_qualities() const
{
    return qualities;
}

const requirement_data::alter_item_comp_vector &requirement_data::get_components() const
{
    return components;
}

requirement_data::alter_item_comp_vector &requirement_data::get_components()
{
    return components;
}
