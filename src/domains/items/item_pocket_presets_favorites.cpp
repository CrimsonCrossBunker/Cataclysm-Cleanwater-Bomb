#include "item_sub_internal.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "player_control.h"
#include "sim/world/world_runtime.h"

#include "options.h"
#include "game.h"
using namespace ccb::internal::item_sub_split;

std::pair<item_location, item_pocket *> item_pocket::best_pocket_in_contents(
    item_location &this_loc, const item &it, const item *avoid,
    const bool allow_sealed, const bool ignore_settings )
{
    std::pair<item_location, item_pocket *> ret( this_loc, nullptr );
    const Character *carrier = this_loc ? this_loc.carrier() : nullptr;
    // If the current pocket has restrictions or blacklists the item or is a holster,
    // try the nested pocket regardless of whether it's soft or rigid.
    const bool ignore_rigidity =
        !settings.accepts_item( it ) ||
        ( !ignore_settings && carrier && ( carrier->world() != nullptr &&
                                           carrier->world()->controls() != nullptr ? carrier->world()->controls()->controlled(
                                                   *carrier ) : carrier->has_native_player_control() ) &&
          settings.is_disabled( carrier->world() ) ) ||
        !get_pocket_data()->get_flag_restrictions().empty() ||
        settings.priority() > 0 || is_holster();
    // item_contents::best_pocket only ever picks CONTAINER pockets, or E_FILE_STORAGE pockets
    // for estorable-exclusive items.  An item without such a pocket always yields nullptr, so
    // skip it before building an item_location (a heap allocation) and recursing into it.
    const bool wants_estorage = ccb::domains::items::is_estorable_exclusive( it );

    for( item &contained_item : contents ) {
        if( &contained_item == &it || &contained_item == avoid ) {
            continue;
        }
        if( !ccb::domains::items::has_pocket_type( contained_item,  pocket_type::CONTAINER ) &&
            !( wants_estorage && ccb::domains::items::has_pocket_type( contained_item,  pocket_type::E_FILE_STORAGE ) ) ) {
            continue;
        }
        item_location new_loc( this_loc, &contained_item );
        std::pair<item_location, item_pocket *> nested_pocket = ccb::domains::items::best_pocket( contained_item,  it, new_loc,
            avoid, allow_sealed, ignore_settings, /*nested=*/true, ignore_rigidity );
        if( nested_pocket.second != nullptr &&
            ( ret.second == nullptr ||
              ret.second->better_pocket( *nested_pocket.second, it, /*nested=*/true ) ) ) {
            ret = nested_pocket;
        }
    }
    return ret;
}

int item_pocket::obtain_cost( const item &it ) const
{
    if( has_item( it ) ) {
        return moves();
    }
    return 0;
}

bool item_pocket::is_ablative() const
{
    return get_pocket_data()->ablative;
}

bool item_pocket::is_holster() const
{
    return get_pocket_data()->holster;
}

const translation &item_pocket::get_description() const
{
    return get_pocket_data()->description;
}

const translation &item_pocket::get_name() const
{
    return get_pocket_data()->name;
}

bool item_pocket::holster_full() const
{
    const pocket_data *p_data = get_pocket_data();
    return p_data->holster && !all_items_top().empty();
}

units::length item_pocket::max_containable_length() const
{
    if( data ) {
        return data->max_item_length;
    }
    return 0_mm;
}

units::length item_pocket::min_containable_length() const
{
    if( data ) {
        return data->min_item_length;
    }
    return 0_mm;
}

units::volume item_pocket::contents_volume() const
{
    if( bulk_fill_volume ) {
        return *bulk_fill_volume;
    }
    units::volume vol = 0_ml;
    for( const item &it : contents ) {
        vol += it.volume();
    }
    return vol;
}

units::mass item_pocket::contains_weight() const
{
    if( bulk_fill_weight ) {
        return *bulk_fill_weight;
    }
    units::mass weight = 0_gram;
    for( const item &it : contents ) {
        weight += it.weight();
    }
    return weight;
}

void item_pocket::begin_bulk_fill()
{
    bulk_fill_volume = contents_volume();
    bulk_fill_weight = contains_weight();
}

void item_pocket::end_bulk_fill()
{
    bulk_fill_volume.reset();
    bulk_fill_weight.reset();
}

units::mass item_pocket::remaining_weight() const
{
    return weight_capacity() - contains_weight();
}

int item_pocket::charges_per_remaining_volume( const item &it ) const
{
    if( !it.count_by_charges() ) {
        return ccb::domains::items::charges_per_volume( it,  remaining_volume(), true );
    }
    // Single pass: subtract the volume of every item that doesn't stack with
    // `it`, and tally charges of those that do. When nothing stacks this
    // reduces to volume_capacity() - contents_volume() == remaining_volume().
    units::volume non_it_volume = volume_capacity();
    int contained_charges = 0;
    for( const item &contained : contents ) {
        if( contained.typeId() == it.typeId() &&
            ( contained.stacks_with( it ) ||
              ( it.made_of( phase_id::LIQUID ) && ccb::domains::items::can_combine( contained,  it ) ) ) ) {
            contained_charges += contained.charges;
        } else {
            non_it_volume -= contained.volume();
        }
    }
    return ccb::domains::items::charges_per_volume( it,  non_it_volume, true ) - contained_charges;
}

int item_pocket::charges_per_remaining_weight( const item &it ) const
{
    if( !it.count_by_charges() ) {
        return ccb::domains::items::charges_per_weight( it,  remaining_weight(), true );
    }
    // Single pass: subtract the weight of every item that doesn't stack with
    // `it`, and tally charges of those that do. When nothing stacks this
    // reduces to weight_capacity() - contains_weight() == remaining_weight().
    units::mass non_it_weight = weight_capacity();
    int contained_charges = 0;
    for( const item &contained : contents ) {
        if( contained.typeId() == it.typeId() &&
            ( contained.stacks_with( it ) ||
              ( it.made_of( phase_id::LIQUID ) && ccb::domains::items::can_combine( contained,  it ) ) ) ) {
            contained_charges += contained.charges;
        } else {
            non_it_weight -= contained.weight();
        }
    }
    return ccb::domains::items::charges_per_weight( it,  non_it_weight, true ) - contained_charges;
}

int item_pocket::best_quality( const quality_id &id ) const
{
    int ret = 0;
    for( const item &it : contents ) {
        ret = std::max( ret, ccb::domains::items::get_quality( it,  id ) );
    }
    return ret;
}

void item_pocket::heat_up()
{
    for( item &it : contents ) {
        if( ccb::domains::items::has_temperature( it ) ) {
            ccb::domains::items::heat_up( it );
        }
    }
}

void item_pocket::add_preset( const item_pocket::favorite_settings &preset )
{
    pocket_presets.emplace_back( preset );
    save_presets();
}

void item_pocket::save_presets()
{
    cata_path file = PATH_INFO::pocket_presets();

    write_to_file( file, [&]( std::ostream & fout ) {
        JsonOut jout( fout, true );
        serialize_presets( jout );
    }, _( "pocket preset configuration" ) );
}

bool item_pocket::has_preset( const std::string &s )
{
    return find_preset( s ) != pocket_presets.end();
}

std::vector<item_pocket::favorite_settings>::iterator item_pocket::find_preset(
    const std::string &s )
{
    std::vector<item_pocket::favorite_settings>::iterator iter = std::find_if( pocket_presets.begin(),
        pocket_presets.end(),
    [&s]( const item_pocket::favorite_settings & preset ) {
        return preset.get_preset_name().value() == s;
    } );
    return iter;
}

void item_pocket::delete_preset( const std::vector<item_pocket::favorite_settings>::iterator
                                 iter )
{
    pocket_presets.erase( iter );
    save_presets();
}

void item_pocket::set_no_rigid( const std::set<sub_bodypart_id> &is_no_rigid )
{
    no_rigid = is_no_rigid;
}

void item_pocket::load_presets()
{
    std::ifstream fin;
    cata_path file = PATH_INFO::pocket_presets();

    std::filesystem::path file_path = file.get_unrelative_path();
    fin.open( file_path, std::ifstream::in | std::ifstream::binary );

    if( fin.good() ) {
        try {
            JsonValue jsin = json_loader::from_path( file );
            deserialize_presets( jsin.get_array() );
        } catch( const JsonError &e ) {
            debugmsg( "Error while loading pocket presets: %s", e.what() );
        }
    }

    fin.close();
}

void item_pocket::serialize_presets( JsonOut &json )
{
    json.start_array();
    for( const item_pocket::favorite_settings &preset : pocket_presets ) {
        preset.serialize( json );
    }
    json.end_array();
}

void item_pocket::deserialize_presets( const JsonArray &ja )
{
    pocket_presets.clear();
    for( JsonObject jo : ja ) {
        item_pocket::favorite_settings preset;
        preset.deserialize( jo );
        pocket_presets.emplace_back( preset );
    }
}

bool item_pocket::ok_all_containers( const item_pocket &pocket )
{
    return pocket.is_type( pocket_type::CONTAINER );
}

bool item_pocket::ok_default_containers( const item_pocket &pocket )
{
    return pocket.is_type( pocket_type::CONTAINER )
           && !pocket.is_forbidden();
}

namespace ccb::domains::items
{
bool default_container_pocket( const item_pocket &pocket )
{
    return item_pocket::ok_default_containers( pocket );
}
} // namespace ccb::domains::items

bool item_pocket::ok_for_solids( const item_pocket &pocket )
{
    return pocket.empty() || pocket.contains_phase( phase_id::SOLID );
}


void item_pocket::favorite_settings::clear()
{
    preset_name = std::nullopt;
    priority_rating = 0;
    item_whitelist.clear();
    item_blacklist.clear();
    category_whitelist.clear();
    category_blacklist.clear();
}

void item_pocket::favorite_settings::set_priority( const int priority )
{
    priority_rating = priority;
}

bool item_pocket::favorite_settings::is_null() const
{
    return item_whitelist.empty() && item_blacklist.empty() &&
           category_whitelist.empty() && category_blacklist.empty() &&
           priority() == 0 && !collapsed && !disabled.has_value() && unload;
}

void item_pocket::favorite_settings::whitelist_item( const itype_id &id )
{
    // whitelisting twice removes the item from the list
    if( item_whitelist.count( id ) ) {
        item_whitelist.erase( id );
        return;
    }
    // remove the item from the blacklist if listed
    if( item_blacklist.count( id ) ) {
        item_blacklist.erase( id );
    }
    item_whitelist.insert( id );
}

void item_pocket::favorite_settings::blacklist_item( const itype_id &id )
{
    // blacklisting twice removes the item from the list
    if( item_blacklist.count( id ) ) {
        item_blacklist.erase( id );
        return;
    }
    // remove the item from the whitelist if listed
    if( item_whitelist.count( id ) ) {
        item_whitelist.erase( id );
    }
    item_blacklist.insert( id );
}

void item_pocket::favorite_settings::clear_item( const itype_id &id )
{
    item_whitelist.erase( id );
    item_blacklist.erase( id );
}

const cata::flat_set<itype_id> &item_pocket::favorite_settings::get_item_whitelist() const
{
    return item_whitelist;
}

const cata::flat_set<itype_id> &item_pocket::favorite_settings::get_item_blacklist() const
{
    return item_blacklist;
}

const cata::flat_set<item_category_id> &
item_pocket::favorite_settings::get_category_whitelist() const
{
    return category_whitelist;
}

const cata::flat_set<item_category_id> &
item_pocket::favorite_settings::get_category_blacklist() const
{
    return category_blacklist;
}

void item_pocket::favorite_settings::whitelist_category( const item_category_id &id )
{
    // whitelisting twice removes the category from the list
    if( category_whitelist.count( id ) ) {
        category_whitelist.erase( id );
        return;
    }
    // remove the category from the blacklist if listed
    if( category_blacklist.count( id ) ) {
        category_blacklist.erase( id );
    }
    category_whitelist.insert( id );
}

void item_pocket::favorite_settings::blacklist_category( const item_category_id &id )
{
    // blacklisting twice removes the category from the list
    if( category_blacklist.count( id ) ) {
        category_blacklist.erase( id );
        return;
    }
    // remove the category from the whitelist if listed
    if( category_whitelist.count( id ) ) {
        category_whitelist.erase( id );
    }
    category_blacklist.insert( id );
}

void item_pocket::favorite_settings::clear_category( const item_category_id &id )
{
    category_blacklist.erase( id );
    category_whitelist.erase( id );
}

/**
 * Check to see if the given item is accepted by this pocket based on player configured rules.
 *
 * The rules are defined in two list:
 *
 * - whitelist - when one or more items are on the list then only those items are accepted.
 * - blacklist - those items listed here are never accepted.
 *
 * When a whitelist is empty and the item is not blacklisted then it will be accepted.
 * Container items will be accepted only when all items inside are accepted.
 *
 * Note that the rules take into account both item id and category which have
 * to be accepted by the rules outlined above for an item to be accepted.
 *
 * @param it item to check.
 * @return true if the item is accepted by this pocket, false otherwise.
 * @see item_pocket::favorite_settings::accepts_container(const item&)
 */
bool item_pocket::favorite_settings::accepts_item( const item &it ) const
{
    // if this pocket is disabled it accepts nothing
    if( disabled.value_or( false ) ) {
        return false;
    }
    const itype_id &id = it.typeId();
    const item_category_id &cat = category_blacklist.empty() && category_whitelist.empty()
                                  ? item_category_id{} :
                                  ccb::domains::items::get_category_of_contents( it ).id;

    // if the item is explicitly listed in either of the lists, then it's clear what to do with it
    if( item_blacklist.count( id ) ) {
        return false;
    }
    if( item_whitelist.count( id ) ) {
        return true;
    }

    // otherwise check the category, the same way
    if( category_blacklist.count( cat ) ) {
        return false;
    }
    if( category_whitelist.count( cat ) ) {
        return true;
    }

    // when the item is container then we are actually checking if pocket accepts
    // container content and not the container itself unless container is blacklisted
    if( it.is_container() && !ccb::domains::items::empty_container( it ) ) {
        const std::list<const item *> items = it.all_items_top();
        return std::all_of( items.begin(), items.end(), [this]( const item * it ) {
            return accepts_item( *it );
        } );
    }
    // finally, if no match was found, see if there were any filters at all,
    // and either allow or deny everything that's fallen through to here.
    if( !category_whitelist.empty() ) {
        return false;  // we've whitelisted only some categories, and this item is not out of those.
    }
    if( !item_whitelist.empty() && category_blacklist.empty() ) {
        // whitelisting only certain items, and not as a means to tweak blacklist.
        return false;
    }
    // no whitelist - everything goes.
    return true;
}

bool item_pocket::favorite_settings::is_collapsed() const
{
    return collapsed;
}

void item_pocket::favorite_settings::set_collapse( bool flag )
{
    collapsed = flag;
}

bool item_pocket::favorite_settings::is_disabled() const
{
    return is_disabled( g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

bool item_pocket::favorite_settings::is_disabled( const ccb::sim::WorldRuntime *world ) const
{
    return disabled.has_value() ? *disabled : options_manager::get_option<bool>( (
                world != nullptr ? world->options() : nullptr ), "AUTO_INSERT_POCKETS_DISABLED" );
}

void item_pocket::favorite_settings::set_disabled( bool flag )
{
    disabled = flag;
}

bool item_pocket::favorite_settings::is_unloadable() const
{
    return unload;
}

void item_pocket::favorite_settings::set_unloadable( bool flag )
{
    unload = flag;
}

void item_pocket::favorite_settings::set_preset_name( const std::string &s )
{
    preset_name = s;
}

void item_pocket::favorite_settings::set_was_edited()
{
    player_edited = true;
}

bool item_pocket::favorite_settings::was_edited() const
{
    return player_edited;
}

const std::optional<std::string> &item_pocket::favorite_settings::get_preset_name() const
{
    return preset_name;
}

template<typename T>
static std::string enumerate( const cata::flat_set<T> &container )
{
    std::vector<std::string> output;
    for( const T &id : container ) {
        output.push_back( id.c_str() );
    }
    return enumerate_as_string( output );
}

void item_pocket::favorite_settings::info( std::vector<iteminfo> &info ) const
{
    favorite_settings::info( info, g != nullptr ? &g->runtime() : nullptr ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
}

void item_pocket::favorite_settings::info( std::vector<iteminfo> &info,
        const ccb::sim::WorldRuntime *world ) const
{
    if( is_disabled( world ) ) {
        info.emplace_back( "BASE", string_format(
                               _( "Items <bad>won't be inserted</bad> into this pocket unless you manually insert them." ) ) );
    }
    if( !unload ) {
        info.emplace_back( "BASE", string_format(
                               _( "Items in this pocket <bad>won't be unloaded</bad> unless you manually drop them." ) ) );
    }
    if( preset_name.has_value() ) {
        info.emplace_back( "BASE", string_format( _( "Preset Name: %s" ), preset_name.value() ) );
    }

    info.emplace_back( "BASE", string_format( "%s %d", _( "Priority:" ), priority_rating ) );
    info.emplace_back( "BASE", string_format( _( "Item Whitelist: %s" ),
            item_whitelist.empty() ? _( "(empty)" ) :
    enumerate_as_string( item_whitelist.begin(), item_whitelist.end(), []( const itype_id & id ) {
        return id->nname( 1 );
    } ) ) );
    info.emplace_back( "BASE", string_format( _( "Item Blacklist: %s" ),
            item_blacklist.empty() ? _( "(empty)" ) :
    enumerate_as_string( item_blacklist.begin(), item_blacklist.end(), []( const itype_id & id ) {
        return id->nname( 1 );
    } ) ) );
    info.emplace_back( "BASE", string_format( _( "Category Whitelist: %s" ),
            category_whitelist.empty() ? _( "(empty)" ) : enumerate( category_whitelist ) ) );
    info.emplace_back( "BASE", string_format( _( "Category Blacklist: %s" ),
            category_blacklist.empty() ? _( "(empty)" ) : enumerate( category_blacklist ) ) );
}

