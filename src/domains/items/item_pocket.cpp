#include "domains/items/item_pocket.h"
#include "domains/items/item_sub_internal.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_water( "water" );

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<pocket_type>( pocket_type data )
{
    switch ( data ) {
    case pocket_type::CONTAINER: return "CONTAINER";
    case pocket_type::MAGAZINE: return "MAGAZINE";
    case pocket_type::MAGAZINE_WELL: return "MAGAZINE_WELL";
    case pocket_type::MOD: return "MOD";
    case pocket_type::CORPSE: return "CORPSE";
    case pocket_type::SOFTWARE: return "SOFTWARE";
    case pocket_type::EBOOK: return "EBOOK";
    case pocket_type::CABLE: return "CABLE";
    case pocket_type::MIGRATION: return "MIGRATION";
    case pocket_type::E_FILE_STORAGE: return "E_FILE_STORAGE";
    case pocket_type::LAST: break;
    }
    cata_fatal( "Invalid valid_target" );
}
// *INDENT-ON*
} // namespace io

std::vector<item_pocket::favorite_settings> item_pocket::pocket_presets;

item_pocket::item_pocket() = default;
item_pocket::item_pocket( const pocket_data *data ) : data( data ) {}
item_pocket::item_pocket( const item_pocket & ) = default;
item_pocket::item_pocket( item_pocket && ) noexcept = default;
item_pocket &item_pocket::operator=( const item_pocket & ) = default;
item_pocket &item_pocket::operator=( item_pocket && ) noexcept = default;
item_pocket::~item_pocket() = default;

std::string pocket_data::check_definition() const
{
    if( type == pocket_type::MOD ||
        type == pocket_type::CORPSE ||
        type == pocket_type::MIGRATION ) {
        return "";
    }
    for( const itype_id &it : item_id_restriction ) {
        if( !it.is_valid() ) {
            return string_format( "item_id %s used in restriction invalid\n", it.str() );
        }
        if( it->phase == phase_id::LIQUID && !watertight ) {
            return string_format( "restricted to liquid item %s but not watertight\n",
                                  it->get_id().str() );
        }
        if( it->phase == phase_id::GAS && !airtight ) {
            return string_format( "restricted to gas item %s but not airtight\n",
                                  it->get_id().str() );
        }
    }
    for( const std::pair<const ammotype, int> &ammo_res : ammo_restriction ) {
        const ammotype &at = ammo_res.first;
        if( !at.is_valid() ) {
            return string_format( "invalid ammotype %s", at.str() );
        }
        const itype_id &it = at->default_ammotype();
        // Abstract ammotypes (e.g. "components", "thrown") intentionally point
        // their default at an undefined itype; ammunition_type::check_consistency
        // skips them and so does the per-pocket phase check.
        if( it.is_empty() || !item::type_is_defined( it ) ) {
            continue;
        }
        if( it->phase == phase_id::LIQUID && !watertight ) {
            return string_format( "restricted to liquid item %s but not watertight\n",
                                  it->get_id().str() );
        }
        if( it->phase == phase_id::GAS && !airtight ) {
            return string_format( "restricted to gas item %s but not airtight\n",
                                  it->get_id().str() );
        }
    }
    if( volume_capacity() == 0_ml ) {
        return "has zero max volume\n";
    }
    if( magazine_well > 0_ml && rigid ) {
        return "rigid overrides magazine_well\n";
    }
    if( magazine_well >= volume_capacity() ) {
        return string_format(
                   "magazine well (%s) larger than pocket volume (%s); "
                   "consider using rigid instead.\n",
                   quantity_to_string( magazine_well ),
                   quantity_to_string( volume_capacity() ) );
    }
    if( max_item_volume && *max_item_volume < min_item_volume ) {
        return "max_item_volume is greater than min_item_volume.  no item can fit.\n";
    }
    if( ( watertight || airtight ) && min_item_volume > 0_ml ) {
        return "watertight or gastight is incompatible with min_item_volume\n";
    }
    return "";
}

void pocket_data::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "pocket_type", type, pocket_type::CONTAINER );
    optional( jo, was_loaded, "ammo_restriction", ammo_restriction );
    optional( jo, was_loaded, "flag_restriction", flag_restrictions );
    optional( jo, was_loaded, "item_restriction", item_id_restriction );
    optional( jo, was_loaded, "material_restriction", material_restriction );
    optional( jo, was_loaded, "allowed_speedloaders", allowed_speedloaders );
    optional( jo, was_loaded, "default_magazine", default_magazine );
    optional( jo, was_loaded, "id", pocket_id );
    optional( jo, was_loaded, "description", description );
    optional( jo, was_loaded, "name", pocket_name );
    if( jo.has_member( "ammo_restriction" ) && ammo_restriction.empty() ) {
        jo.throw_error( "pocket defines empty ammo_restriction" );
    }
    if( jo.has_member( "flag_restrictions" ) && flag_restrictions.empty() ) {
        jo.throw_error( "pocket defines empty flag_restrictions" );
    }
    if( jo.has_member( "item_restriction" ) && item_id_restriction.empty() ) {
        jo.throw_error( "pocket defines empty item_restriction" );
    }
    if( !item_id_restriction.empty() ) {
        std::vector<itype_id> item_restriction;
        mandatory( jo, was_loaded, "item_restriction", item_restriction );
        default_magazine = item_restriction.front();
    }
    // ammo_restriction is a type of override, making the mandatory members not mandatory and superfluous
    // putting it in an if statement like this should allow for report_unvisited_member to work here
    if( ammo_restriction.empty() ) {
        optional( jo, was_loaded, "min_item_volume", min_item_volume, volume_reader(), 0_ml );
        units::volume temp = -1_ml;
        optional( jo, was_loaded, "max_item_volume", temp, volume_reader(), temp );
        if( temp != -1_ml ) {
            max_item_volume = temp;
        }
        optional( jo, was_loaded, "max_contains_volume", raw_volume_capacity, volume_reader(),
                  max_volume_for_container );
        optional( jo, was_loaded, "max_contains_weight", max_contains_weight, mass_reader(),
                  max_weight_for_container );
        optional( jo, was_loaded, "max_item_length", max_item_length,
                  units::default_length_from_volume( raw_volume_capacity ) * M_SQRT2 );
        optional( jo, was_loaded, "min_item_length", min_item_length );
        optional( jo, was_loaded, "extra_encumbrance", extra_encumbrance, 0 );
        optional( jo, was_loaded, "volume_encumber_modifier", volume_encumber_modifier, 1 );
        optional( jo, was_loaded, "ripoff", ripoff, 0 );
        optional( jo, was_loaded, "activity_noise", activity_noise );
    }
    optional( jo, was_loaded, "spoil_multiplier", spoil_multiplier, 1.0f );
    optional( jo, was_loaded, "insulation", insulation, 1.0f );
    optional( jo, was_loaded, "weight_multiplier", weight_multiplier, 1.0f );
    optional( jo, was_loaded, "volume_multiplier", volume_multiplier, 1.0f );
    optional( jo, was_loaded, "magazine_well", magazine_well, volume_reader(), 0_ml );
    optional( jo, was_loaded, "moves", moves, 100 );
    optional( jo, was_loaded, "fire_protection", fire_protection, false );
    optional( jo, was_loaded, "watertight", watertight, false );
    optional( jo, was_loaded, "airtight", airtight, false );
    optional( jo, was_loaded, "open_container", open_container, false );
    optional( jo, was_loaded, "transparent", transparent, false );
    optional( jo, was_loaded, "rigid", rigid, false );
    optional( jo, was_loaded, "forbidden", forbidden, false );
    optional( jo, was_loaded, "holster", holster );
    optional( jo, was_loaded, "ablative", ablative );
    optional( jo, was_loaded, "inherits_flags", inherits_flags );
    optional( jo, was_loaded, "ememory_max", ememory_max );
    // if ablative also flag as a holster so it only holds 1 item
    if( ablative ) {
        holster = true;
    }
    optional( jo, was_loaded, "sealed_data", sealed_data );
}

void sealable_data::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "spoil_multiplier", spoil_multiplier, 1.0f );
}

void pocket_noise::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "volume", volume, 0 );
    optional( jo, was_loaded, "chance", chance, 0 );
}

bool item_pocket::operator==( const item_pocket &rhs ) const
{
    return *data == *rhs.data;
}

bool pocket_data::operator==( const pocket_data &rhs ) const
{
    return rigid == rhs.rigid &&
           watertight == rhs.watertight &&
           airtight == rhs.airtight &&
           fire_protection == rhs.fire_protection &&
           get_flag_restrictions() == rhs.get_flag_restrictions() &&
           ammo_restriction == rhs.ammo_restriction &&
           item_id_restriction == rhs.item_id_restriction &&
           material_restriction == rhs.material_restriction &&
           type == rhs.type &&
           volume_capacity() == rhs.volume_capacity() &&
           min_item_volume == rhs.min_item_volume &&
           max_contains_weight == rhs.max_contains_weight &&
           spoil_multiplier == rhs.spoil_multiplier &&
           weight_multiplier == rhs.weight_multiplier &&
           moves == rhs.moves;
}

const pocket_data::FlagsSetType &pocket_data::get_flag_restrictions() const
{
    return flag_restrictions;
}

void pocket_data::add_flag_restriction( const flag_id &flag )
{
    flag_restrictions.insert( flag );
}

bool item_pocket::same_contents( const item_pocket &rhs ) const
{
    if( contents.size() != rhs.contents.size() ) {
        return false;
    }
    return std::equal( contents.begin(), contents.end(),
                       rhs.contents.begin(), rhs.contents.end(),
    []( const item & a, const item & b ) {
        return a.typeId() == b.typeId() &&
               a.charges == b.charges &&
               ccb::domains::items::same_contents( a,  b );
    } );
}

void item_pocket::restack()
{
    restack( nullptr );
}

item *restack_charge_items( std::list<item> &contents, item *tracked )
{
    struct candidate {
        std::list<item>::iterator iter;
        size_t next;
    };
    std::vector<candidate> stackable;
    for( auto iter = contents.begin(); iter != contents.end(); ++iter ) {
        if( iter->count_by_charges() ) {
            stackable.push_back( { iter, stackable.size() + 1 } );
        }
    }
    const size_t end = stackable.size();
    size_t head = 0;
    size_t outer = head;
    while( outer != end ) {
        bool rescan = false;
        size_t previous = end;
        for( size_t inner = head; inner != end; ) {
            if( inner == outer || !ccb::domains::items::combine( *(stackable[outer].iter),  *stackable[inner].iter ) ) {
                previous = inner;
                inner = stackable[inner].next;
                continue;
            }
            if( &*stackable[inner].iter == tracked ) {
                tracked = &*stackable[outer].iter;
            }
            contents.erase( stackable[inner].iter );
            const size_t next = stackable[inner].next;
            if( previous == end ) {
                head = next;
            } else {
                stackable[previous].next = next;
            }
            inner = next;
            if( stackable[head].iter != contents.begin() ) {
                rescan = true;
                break;
            }
            outer = head;
        }
        outer = rescan ? head : stackable[outer].next;
    }
    return tracked;
}

item *item_pocket::restack( /*const*/ item *it )
{
    item *ret = it;
    if( contents.size() <= 1 ) {
        return ret;
    }
    if( is_type( pocket_type::MAGAZINE ) ) {
        // Restack magazine contents in a way that preserves order of items
        for( auto iter = contents.begin(); iter != contents.end(); ) {
            if( !iter->count_by_charges() ) {
                ++iter;
                continue;
            }

            auto next = std::next( iter, 1 );
            if( next == contents.end() ) {
                break;
            }

            if( ccb::domains::items::combine( *(iter),  *next ) ) {
                // next was placed in iter, check if next was the item that we track
                if( &( *next ) == ret ) {
                    ret = &( *iter );
                }
                contents.erase( next );
            } else {
                ++iter;
            }
        }
        return ret;
    }
    return restack_charge_items( contents, ret );
}

bool item_pocket::has_item_stacks_with( const item &it ) const
{
    for( const item &inside : contents ) {
        if( it.stacks_with( inside ) ) {
            return true;
        }
    }
    return false;
}

bool item_pocket::better_pocket( const item_pocket &rhs, const item &it, bool nested ) const
{
    if( this->settings.priority() != rhs.settings.priority() ) {
        // Priority overrides all other factors.
        return rhs.settings.priority() > this->settings.priority();
    }

    // if we've somehow bypassed the pocket autoinsert rules, check them here
    if( !rhs.settings.accepts_item( it ) ) {
        return false;
    } else if( !this->settings.accepts_item( it ) ) {
        return true;
    }

    const bool rhs_whitelisted = !rhs.settings.get_item_whitelist().empty() ||
                                 !rhs.settings.get_category_whitelist().empty();
    const bool lhs_whitelisted = !this->settings.get_item_whitelist().empty() ||
                                 !this->settings.get_category_whitelist().empty();
    if( rhs_whitelisted != lhs_whitelisted ) {
        return rhs_whitelisted;
    }

    const bool rhs_it_stack = rhs.has_item_stacks_with( it );
    if( has_item_stacks_with( it ) != rhs_it_stack ) {
        return rhs_it_stack;
    }

    if( data->ammo_restriction.empty() != rhs.data->ammo_restriction.empty() ) {
        // pockets restricted by ammo should try to get filled first
        return !rhs.data->ammo_restriction.empty();
    }

    if( data->get_flag_restrictions().empty() != rhs.data->get_flag_restrictions().empty() ) {
        // pockets restricted by flag should try to get filled first
        return !rhs.data->get_flag_restrictions().empty();
    }

    if( it.is_comestible() && it.get_comestible()->spoils != 0_seconds ) {
        // a lower spoil multiplier is better
        return rhs.spoil_multiplier() < spoil_multiplier();
    }

    if( it.made_of( phase_id::SOLID ) && !ccb::domains::items::is_frozen_liquid( it ) ) {
        if( data->watertight != rhs.data->watertight ) {
            return !rhs.data->watertight;
        }
    }

    if( ccb::domains::items::is_frozen_liquid( it ) ) {
        if( data->watertight != rhs.data->watertight ) {
            return rhs.data->watertight;
        }
    }

    //Skip irrelevant properties of nested containers
    if( nested ) {
        return false;
    }

    if( rhs.data->extra_encumbrance != data->extra_encumbrance ) {
        // pockets with less extra encumbrance should be prioritized
        return rhs.data->extra_encumbrance < data->extra_encumbrance;
    }

    if( data->ripoff != rhs.data->ripoff ) {
        // pockets without ripoff chance should be prioritized
        return rhs.data->ripoff < data->ripoff;
    }

    if( data->rigid != rhs.data->rigid ) {
        // Prefer rigid containers, as their fixed volume is wasted unless filled
        return rhs.data->rigid;
    }

    if( remaining_volume() != rhs.remaining_volume() ) {
        // we want the least amount of remaining volume
        return rhs.remaining_volume() < remaining_volume();
    }

    return rhs.obtain_cost( it ) < obtain_cost( it );
}

bool item_pocket::stacks_with( const item_pocket &rhs, int depth, int maxdepth ) const
{
    if( _sealed != rhs._sealed ) {
        return false;
    }
    return ( empty() && rhs.empty() ) || std::equal( contents.begin(), contents.end(),
            rhs.contents.begin(), rhs.contents.end(),
    [depth, maxdepth]( const item & a, const item & b ) {
        return depth < maxdepth && a.charges == b.charges &&
               a.stacks_with( b, false, false, false, depth + 1, maxdepth );
    } );
}

bool item_pocket::is_funnel_container( units::volume &bigger_than ) const
{
    // should not be static, since after reloading some members of the item objects,
    // such as item types, may be invalidated.
    const std::vector<item> allowed_liquids{
        item( itype_water, calendar::turn_zero, 1 ),
    };
    if( !data->watertight ) {
        return false;
    }
    if( sealable() && _sealed ) {
        return false;
    }
    for( const item &liquid : allowed_liquids ) {
        if( can_contain( liquid ).success() ) {
            bigger_than = remaining_volume();
            return true;
        }
    }
    return false;
}

bool item_pocket::is_restricted() const
{
    return !data->get_flag_restrictions().empty() || !data->ammo_restriction.empty();
}


units::volume pocket_data::volume_capacity() const
{
    if( ammo_restriction.empty() ) {
        return raw_volume_capacity;
    }
    // If pocket is ammo-restricted, its volume capacity is derived from its ammo capacity.
    // Find all valid ammo itypes
    std::vector<const itype *> ammo_types = Item_factory::find( [&]( const itype & t ) {
        return t.ammo && ammo_restriction.count( t.ammo->type );
    } );
    // Figure out which has the greatest volume and calculate on that basis
    units::volume max_total_volume = 0_ml;
    for( const auto *ammo_type : ammo_types ) {
        int stack_size = ammo_type->stack_size ? ammo_type->stack_size : 1;
        int max_count = ammo_restriction.at( ammo_type->ammo->type );
        units::volume this_volume =
            1_ml * divide_round_up( ammo_type->volume * max_count / 1_ml, stack_size );
        max_total_volume = std::max( max_total_volume, this_volume );
    }
    return max_total_volume;
}


void pocket_constraint::constrain_by( const item_pocket *outer )
{
    if( !in_rigid ) {
        volume_capacity = std::min( volume_capacity, outer->volume_capacity() );
        units::volume rem_vol = outer->remaining_volume();
        remaining_volume = std::min( remaining_volume, rem_vol );
        is_dominated = is_dominated || (
                           remaining_volume <= rem_vol
                           && !outer->is_restricted()
                           && !outer->is_holster() //if we're in a holster, the holster can't contain anything else, so can't dominate
                           // NB: we could check if white/blacklists allow a superset of items, but this seems reasonable
                           && outer->settings.get_category_blacklist().empty()
                           && outer->settings.get_item_blacklist().empty()
                           && outer->settings.get_category_whitelist().empty()
                           && outer->settings.get_item_whitelist().empty()
                       );
    }
    in_rigid |= outer->rigid();
    max_containable_length = std::min( max_containable_length, outer->max_containable_length() );
    if( outer->get_pocket_data()->max_item_volume.has_value() ) {
        max_item_volume = ( max_item_volume == 0_ml ) ? outer->get_pocket_data()->max_item_volume.value() :
                          std::min( outer->get_pocket_data()->max_item_volume.value(), max_item_volume );
    }
}

void pocket_constraint::constrain_by( const pocket_constraint &outer )
{
    if( !in_rigid ) {
        volume_capacity = std::min( volume_capacity, outer.volume_capacity );
        units::volume rem_vol = outer.remaining_volume;
        remaining_volume = std::min( remaining_volume, rem_vol );
    }
    in_rigid |= outer.in_rigid;
    max_containable_length = std::min( max_containable_length, outer.max_containable_length );
    if( outer.max_item_volume > 0_ml ) {
        max_item_volume = ( max_item_volume == 0_ml ) ? outer.max_item_volume : std::min(
                              outer.max_item_volume, max_item_volume );
    }
}

pocket_constraint::pocket_constraint( const item_pocket *pocket ) : pocket_constraint{}
{
    if( pocket != nullptr ) {
        constrain_by( pocket );
    }
    is_dominated = false;
}

bool pocket_constraint::operator==( const pocket_constraint &o ) const
{
    return weight_capacity == o.weight_capacity
           && max_containable_length == o.max_containable_length
           && volume_capacity == o.volume_capacity
           && remaining_volume == o.remaining_volume
           && max_item_volume == o.max_item_volume;
}

bool pocket_constraint::operator!=( const pocket_constraint &o ) const
{
    return !( *this == o );
}

void item_pocket::release_current_nodes( std::list<item> &nodes )
{
    nodes.splice( nodes.end(), contents );
}

void item_pocket::reuse_current_nodes( std::list<item> &nodes )
{
    item::reuse_current_nodes( nodes, contents );
}
