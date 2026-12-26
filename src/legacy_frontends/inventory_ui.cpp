#include "legacy_frontends/menus/inventory_ui.h"

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_location.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include <chrono>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_set>

#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/items/contents_change_handler.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/input/input.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "legacy_frontends/menus/trade_ui.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#if defined(__ANDROID__)
    #include <SDL_keyboard.h>
#endif

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/menus/inventory_ui_internal.h"

using namespace ccb::legacy_frontends::menus::inv_ui_detail;

namespace ccb::legacy_frontends::menus::inv_ui_detail
{
namespace
{
const flag_id flag_NO_UNLOAD_val( "NO_UNLOAD" );
const flag_id flag_SHREDDED_val( "SHREDDED" );
const item_category_id cat_BIONIC_FUEL_SOURCE_val( "BIONIC_FUEL_SOURCE" );
const item_category_id cat_INTEGRATED_val( "INTEGRATED" );
const item_category_id cat_ITEMS_WORN_val( "ITEMS_WORN" );
const item_category_id cat_WEAPON_HELD_val( "WEAPON_HELD" );

startup_timer tp_start_val;
using name_cache_t = std::unordered_map<item const *, item_name_t>;
name_cache_t item_name_cache;
int item_name_cache_users = 0;
} // namespace

startup_timer &tp_start()
{
    return tp_start_val;
}

void debug_print_timer( startup_timer const &tp, std::string const &msg )
{
    startup_timer const tp_now =
        std::chrono::time_point_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() );
    add_msg_debug( debugmode::DF_GAME, "%s: %i ms", msg, ( tp_now - tp ).count() );
}

void inc_item_name_cache_users()
{
    ++item_name_cache_users;
}

void dec_item_name_cache_users()
{
    if( --item_name_cache_users <= 0 ) {
        item_name_cache_users = 0;
        item_name_cache.clear();
    }
}

item_name_t &get_cached_name( item const *it )
{
    auto iter = item_name_cache.find( it );
    if( iter == item_name_cache.end() ) {
        return item_name_cache
               .emplace( it, item_name_t{ remove_color_tags( it->tname( 1, tname::tname_sort_key ) ),
                                          remove_color_tags( it->tname( 1, tname::unprefixed_tname, true ) ),
                                          ccb::domains::items::aggregated_contents( *( it ) ).count } )
               .first->second;
    }
    return iter->second;
}

item_location get_topmost_parent( item_location const &topmost, item_location const &loc,
                                  bool loc_shown )
{
    return loc_shown ? topmost ? topmost : loc : item_location{};
}

parent_path_t path_to_top( inventory_entry const &e, inventory_selector_preset const &pr )
{
    item_location it = e.any_item();
    parent_path_t path{ it };
    while( it.has_parent() ) {
        it = it.parent_item();
        if( pr.is_shown( it ) ) {
            path.emplace_back( it );
        }
    }
    return path;
}

void move_if( std::vector<inventory_entry> &src, std::vector<inventory_entry> &dst,
              pred_t const &pred )
{
    for( auto it = src.begin(); it != src.end(); ) {
        if( pred( *it ) ) {
            if( it->is_item() ) {
                dst.emplace_back( std::move( *it ) );
            }
            it = src.erase( it );
        } else {
            ++it;
        }
    }
}

bool always_yes( const inventory_entry & )
{
    return true;
}

bool return_item( const inventory_entry &entry )
{
    return entry.is_item();
}

bool is_container( const item_location &loc )
{
    return loc.where() == item_location::type::container;
}

bool is_worn_id( item_category_id const &id )
{
    return id == cat_ITEMS_WORN_val || id == cat_INTEGRATED_val ||
           id == cat_BIONIC_FUEL_SOURCE_val;
}

item_category const *wielded_worn_category( item_location const &loc, Character const &u )
{
    if( loc == u.get_wielded_item() ) {
        return &cat_WEAPON_HELD_val.obj();
    }
    if( u.is_worn( *loc ) || ( loc.has_parent() && is_worn_ablative( loc.parent_item(), loc ) ) ) {
        if( loc->has_flag( flag_BIONIC_FUEL_SOURCE ) ) {
            return &cat_BIONIC_FUEL_SOURCE_val.obj();
        }
        if( loc->has_flag( flag_INTEGRATED ) ) {
            return &cat_INTEGRATED_val.obj();
        }
        return &cat_ITEMS_WORN_val.obj();
    }
    return nullptr;
}

const flag_id &flag_no_unload()
{
    return flag_NO_UNLOAD_val;
}

const flag_id &flag_shredded()
{
    return flag_SHREDDED_val;
}

const item_category_id &cat_bionic_fuel_source()
{
    return cat_BIONIC_FUEL_SOURCE_val;
}

const item_category_id &cat_integrated()
{
    return cat_INTEGRATED_val;
}

const item_category_id &cat_items_worn()
{
    return cat_ITEMS_WORN_val;
}

const item_category_id &cat_weapon_held()
{
    return cat_WEAPON_HELD_val;
}
} // namespace ccb::legacy_frontends::menus::inv_ui_detail

bool is_worn_ablative( item_location const &container, item_location const &child )
{
    // if the item is in an ablative pocket then put it with the item it is in
    // first do a short circuit test if the parent has ablative pockets at all
    return ccb::domains::items::is_ablative( *( container ) ) &&
           ( g != nullptr && g->runtime().primary_avatar() != nullptr &&
             g->runtime().player().is_worn( *( container ) ) ) &&
           child.parent_pocket()->get_pocket_data()->ablative;
}

bool inventory_selector::skip_unselectable = false;

bool inventory_entry::operator==( const inventory_entry &other ) const
{
    return get_category_ptr() == other.get_category_ptr() && locations == other.locations;
}

namespace
{
class selection_column_preset : public inventory_selector_preset
{
    public:
        selection_column_preset() = default;
        std::string get_caption( const inventory_entry &entry ) const override {
            std::string res;
            const size_t available_count = entry.get_available_count();
            const item_location &item = entry.any_item();

            if( !item->count_by_charges() && entry.chosen_count > 0 && entry.chosen_count < available_count ) {
                //~ %1$s: chosen count, %2$s: available count. The replaced string is an item measure prefix, so this entire sentence would be something like "1.25kg canned beans of 2kg canned beans"
                res += string_format( pgettext( "count", "%1$s of %2$s" ),
                                      entry.any_item()->type->item_measure_prefix( entry.chosen_count ),
                                      entry.any_item()->type->item_measure_prefix( available_count ) ) + " ";
            } else if( available_count != 1 && !item->count_by_charges() ) {
                res += string_format( "%s ", entry.any_item()->type->item_measure_prefix( available_count ) );
            }
            if( ccb::domains::items::is_money( *( item ) ) ) {
                cata_assert( available_count == entry.get_stack_size() );
                if( entry.chosen_count > 0 && entry.chosen_count < available_count ) {
                    res += ccb::domains::items::display_money( *( item ),  available_count, item->ammo_remaining( ),
                            entry.get_selected_charges() );
                } else {
                    res += ccb::domains::items::display_money( *( item ),  available_count, item->ammo_remaining( ) );
                }
            } else if( item->count_by_charges() ) {
                const size_t total = entry.get_total_charges();
                if( entry.chosen_count > 0 && entry.chosen_count < available_count ) {
                    const size_t selected = entry.get_stack_size() > 1 ?
                                            entry.get_selected_charges() : entry.chosen_count;
                    res += string_format( "%s (%s)", item->display_name( total, false, false ),
                                          string_format( pgettext( "count", "%1$s of %2$s" ),
                                                         item->type->item_measure_prefix( selected ),
                                                         item->type->item_measure_prefix( total ) ) );
                } else {
                    res += ccb::domains::items::display_name_with_count( *( item ),  total );
                }
            } else {
                res += item->display_name( available_count );
            }
            return res;
        }

        nc_color get_color( const inventory_entry &entry ) const override {
            Character &player_character = get_player_character();
            if( entry.is_item() ) {
                if( entry.any_item() == player_character.get_wielded_item() ) {
                    return c_light_blue;
                } else if( player_character.is_worn( *entry.any_item() ) ) {
                    return c_cyan;
                }
            }
            return inventory_selector_preset::get_color( entry );
        }
};
} // namespace

static const selection_column_preset selection_preset{};


namespace ccb::legacy_frontends::menus::inv_ui_detail
{
const inventory_selector_preset &get_selection_preset()
{
    return selection_preset;
}
} // namespace ccb::legacy_frontends::menus::inv_ui_detail

bool inventory_entry::is_hidden( std::optional<bool> const &hide_entries_override ) const
{
    if( !is_item() ) {
        return false;
    }

    if( is_collation_entry() && collation_meta->collapsed ) {
        return true;
    }

    if( !topmost_parent ) {
        return false;
    }

    item_location item = locations.front();
    if( hide_entries_override && topmost_parent && topmost_parent->is_container() ) {
        return *hide_entries_override;
    }
    while( item.has_parent() && item != topmost_parent ) {
        if( item.parent_pocket()->settings.is_collapsed() ) {
            return true;
        }
        item = item.parent_item();
    }
    return false;
}

int inventory_entry::get_total_charges() const
{
    int result = 0;
    for( const item_location &location : locations ) {
        result += location->charges;
    }
    return result;
}

int inventory_entry::get_selected_charges() const
{
    cata_assert( chosen_count <= locations.size() );
    int result = 0;
    for( size_t i = 0; i < chosen_count; ++i ) {
        const item_location &location = locations[i];
        result += location->charges;
    }
    return result;
}

size_t inventory_entry::get_available_count() const
{
    if( locations.size() == 1 ) {
        return any_item()->count();
    } else {
        return locations.size();
    }
}

int inventory_entry::get_invlet() const
{
    if( custom_invlet != INT_MIN ) {
        return custom_invlet;
    }
    if( !is_item() ) {
        return '\0';
    }
    return any_item()->invlet;
}

nc_color inventory_entry::get_invlet_color() const
{
    if( !is_selectable() ) {
        return c_dark_gray;
    } else if( get_player_character().inventory_state().inv->assigned_invlet.count( get_invlet() ) ) {
        return c_yellow;
    } else {
        return c_white;
    }
}

void inventory_entry::update_cache()
{
    item_name_t &names = get_cached_name( &*any_item() );
    cached_name = &names.sort_key;
    contents_count = names.contents_count;
    cached_name_full = &names.full_name;
}

void inventory_entry::cache_denial( inventory_selector_preset const &preset ) const
{
    if( !denial ) {
        denial.emplace( preset.get_denial( *this ) );
        enabled = denial->empty();
    }
    if( is_collation_header() ) {
        collation_meta->enabled = denial->empty();
    }
}

const item_category *inventory_entry::get_category_ptr() const
{
    if( cached_category_ptr != nullptr ) {
        return cached_category_ptr;
    }
    if( custom_category != nullptr ) {
        cached_category_ptr = custom_category;
        return cached_category_ptr;
    }
    if( !is_item() ) {
        return nullptr;
    }
    cached_category_ptr = &ccb::domains::items::get_category_of_contents( *( any_item() ) );
    return cached_category_ptr;
}

inventory_column::inventory_column( const inventory_selector_preset &preset ) :
    preset( preset )
{
    hide_entries_override = uistate.hide_entries_override;
    cells.resize( preset.get_cells_count() );
}

bool inventory_column::activatable() const
{
    return std::any_of( entries.begin(), entries.end(), [this]( const inventory_entry & e ) {
        return e.is_highlightable( skip_unselectable );
    } );
}

inventory_entry *inventory_column::find_by_invlet( int invlet ) const
{
    for( const inventory_entry &elem : entries ) {
        if( elem.is_item() && elem.get_invlet() == invlet ) {
            return const_cast<inventory_entry *>( &elem );
        }
    }
    return nullptr;
}

inventory_entry *inventory_column::find_by_location( item_location const &loc, bool hidden ) const
{
    std::vector<inventory_entry> const &ents = hidden ? entries_hidden : entries;
    for( const inventory_entry &elem : ents ) {
        if( elem.is_item() ) {
            for( const item_location &it : elem.locations ) {
                if( it == loc ) {
                    return const_cast<inventory_entry *>( &elem );
                }
            }
        }
    }
    return nullptr;
}

size_t inventory_column::get_width() const
{
    return std::max( get_cells_width(), reserved_width );
}

size_t inventory_column::get_height() const
{
    return std::min( entries.size(), height );
}

void inventory_column::toggle_skip_unselectable( const bool skip )
{
    skip_unselectable = skip;
}

inventory_selector_preset::inventory_selector_preset()
{
    append_cell(
    std::function<std::string( const inventory_entry & )>( [ this ]( const inventory_entry & entry ) {
        return get_caption( entry );
    } ) );
}

bool inventory_selector_preset::is_shown( const item_location & ) const
{
    return true;
}

bool inventory_selector_preset::sort_compare( const inventory_entry &lhs,
        const inventory_entry &rhs ) const
{
    auto const sort_key = []( inventory_entry const & e ) {
        return std::make_tuple( *e.cached_name, e.contents_count, *e.cached_name_full,
                                ccb::domains::items::link_sort_key( *( e.any_item() ) ), e.generation );
    };
    return localized_compare( sort_key( lhs ), sort_key( rhs ) );
}

bool inventory_selector_preset::cat_sort_compare( const inventory_entry &lhs,
        const inventory_entry &rhs ) const
{
    return *lhs.get_category_ptr() < *rhs.get_category_ptr();
}

nc_color inventory_selector_preset::get_color( const inventory_entry &entry ) const
{
    if( !entry.is_item() ) {
        return c_magenta;
    }
    const Character *const viewer =
        ( g != nullptr && g->runtime().primary_avatar() != nullptr ) ? &g->runtime().player() : nullptr;
    return ccb::domains::items::color_in_inventory( *( entry.any_item() ), viewer );
}

std::function<bool( const inventory_entry & )> inventory_selector_preset::get_filter(
    const std::string &filter ) const
{
    auto item_filter = basic_item_filter( filter );

    return [item_filter]( const inventory_entry & e ) {
        return item_filter( *e.any_item() );
    };
}

std::string inventory_selector_preset::get_caption( const inventory_entry &entry ) const
{
    size_t count = entry.get_stack_size();
    std::string disp_name;
    if( ccb::domains::items::is_money( *( entry.any_item() ) ) ) {
        disp_name = ccb::domains::items::display_money( *( entry.any_item() ),  count,
                    entry.any_item()->ammo_remaining( ) );
    } else {
        count = entry.any_item()->count_by_charges() ? entry.get_total_charges() : count;
        return ccb::domains::items::display_name_with_count( *( entry.any_item() ),  count, true );
    }

    return ( count > 1 ) ? string_format( "%s %s",
                                          entry.any_item()->type->item_measure_prefix( count ), disp_name ) : disp_name;
}

std::string inventory_selector_preset::get_denial( const inventory_entry &entry ) const
{
    return entry.is_item() ? get_denial( entry.any_item() ) : std::string();
}

std::string inventory_selector_preset::get_cell_text( const inventory_entry &entry,
        size_t cell_index ) const
{
    if( cell_index >= cells.size() ) {
        debugmsg( "Invalid cell index %d.", cell_index );
        return "it's a bug!";
    }
    if( !entry ) {
        return std::string();
    } else if( entry.is_item() ) {
        std::string text = cells[cell_index].get_text( entry );
        const item &actual_item = *entry.locations.front();
        const std::string info_display = get_option<std::string>( "DETAILED_CONTAINERS" );
        // if we want no additional info skip this
        if( info_display != "NONE" ) {
            // if we want additional info for all items or it is worn then add the additional info
            if( info_display == "ALL" || ( info_display == "WORN" &&
                                           is_worn_id( entry.get_category_ptr()->get_id() ) &&
                                           g != nullptr && g->runtime().primary_avatar() != nullptr &&
                                           g->runtime().player().is_worn( actual_item ) ) ) {
                if( cell_index == 0 && !text.empty() &&
                    actual_item.is_container() && ccb::domains::items::has_unrestricted_pockets( actual_item ) ) {
                    auto ok_unrestricted_container = []( const item_pocket & pocket ) {
                        return item_pocket::ok_default_containers( pocket ) && !pocket.is_restricted();
                    };
                    const units::volume total_capacity = ccb::domains::items::get_volume_capacity( actual_item,
                                                         ok_unrestricted_container );
                    const units::mass total_capacity_weight = ccb::domains::items::get_total_weight_capacity(
                                actual_item,  true );
                    const units::length max_containable_length = ccb::domains::items::max_containable_length(
                                actual_item,  true );

                    const units::volume actual_capacity = ccb::domains::items::get_contents_volume( actual_item,
                                                          ok_unrestricted_container );
                    const units::mass actual_capacity_weight = ccb::domains::items::get_total_contained_weight(
                                actual_item,  true );

                    container_data container_data = {
                        actual_capacity,
                        total_capacity,
                        actual_capacity_weight,
                        total_capacity_weight,
                        max_containable_length
                    };
                    std::string formatted_string = container_data.to_formatted_string();

                    text = text + string_format( " %s", formatted_string );
                }
            }
        }
        return text;
    } else if( cell_index != 0 ) {
        return replace_colors( cells[cell_index].title );
    } else {
        return entry.get_category_ptr()->name_header();
    }
}

bool inventory_selector_preset::is_stub_cell( const inventory_entry &entry,
        size_t cell_index ) const
{
    if( !entry.is_item() ) {
        return false;
    }
    const std::string &text = entry.get_entry_cell_cache( *this ).text[ cell_index ];
    return text.empty() || text == cells[cell_index].stub;
}

void inventory_selector_preset::append_cell( const
        std::function<std::string( const item_location & )> &func,
        const std::string &title, const std::string &stub )
{
    // Don't capture by reference here. The func should be able to die earlier than the object itself
    append_cell( std::function<std::string( const inventory_entry & )>( [ func ](
    const inventory_entry & entry ) {
        return func( entry.any_item() );
    } ), title, stub );
}

void inventory_selector_preset::append_cell( const
        std::function<std::string( const inventory_entry & )> &func,
        const std::string &title, const std::string &stub )
{
    const auto iter = std::find_if( cells.begin(), cells.end(), [ &title ]( const cell_t &cell ) {
        return cell.title == title;
    } );
    if( iter != cells.end() ) {
        debugmsg( "Tried to append a duplicate cell \"%s\": ignored.", title.c_str() );
        return;
    }
    cells.emplace_back( func, title, stub );
}

std::string inventory_selector_preset::cell_t::get_text( const inventory_entry &entry ) const
{
    return replace_colors( func( entry ) );
}

const item_location &inventory_holster_preset::get_holster() const
{
    return holster;
}

bool inventory_holster_preset::is_shown( const item_location &contained ) const
{
    if( contained == holster ) {
        return false;
    }
    if( contained.eventually_contains( holster ) || holster.eventually_contains( contained ) ) {
        return false;
    }
    if( !is_container( contained ) && contained->made_of( phase_id::LIQUID ) &&
        !ccb::domains::items::is_frozen_liquid( *( contained ) ) ) {
        // spilt liquid cannot be picked up
        return false;
    }
    //only hide if it is in the toplevel of holster (to allow shuffling of items inside a bag)
    for( const item *it : holster->all_items_top() ) {
        if( it == contained.get_item() ) {
            return false;
        }
    }

    return true;
}

std::string inventory_holster_preset::get_denial( const item_location &it ) const
{
    if( who->is_worn( *it ) ) {
        ret_val<void> const ret = who->can_takeoff( *it );
        if( !ret.success() ) {
            return ret.str();
        }
    }

    if( ccb::domains::items::is_bucket_nonempty( *( it ) ) ) {
        return "item would spill";
    }

    item item_copy( *it );
    item_copy.charges = 1;
    item_location parent = it.has_parent() ? it.parent_item() : item_location();

    ret_val<void> ret = ccb::domains::items::can_contain( *( holster ),  item_copy, false, false, true,
                        false, parent );
    if( !ret.success() ) {
        return !ret.str().empty() ? ret.str() : "item can't be stored there";
    }

    ret = holster.parents_can_contain_recursive( &item_copy );
    if( !ret.success() ) {
        return !ret.str().empty() ? ret.str() : "item can't be stored there";
    }

    return {};
}

