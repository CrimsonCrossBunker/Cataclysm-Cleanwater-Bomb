#include "domains/items/item_tname.h"
#include "domains/items/item_tname_internal.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/items/relic.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_barrel_small( "barrel_small" );

using segment_bitset = tname::segment_bitset;
using ccb::internal::item_tname_split::tname_world_or_legacy;

namespace
{

std::string noop( item const & /* it */, unsigned int /* quantity */,
                  segment_bitset const & /* segments */ )
{
    return {};
}

std::string clothing_size( item const &it, unsigned int /* quantity */,
                           segment_bitset const &/* segments */ )
{
    const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it );
    if( rt == nullptr || rt->primary_avatar() == nullptr ) {
        return !it.has_flag( flag_FIT ) && it.has_flag( flag_VARSIZE ) ? _( " (poor fit)" ) : std::string();
    }
    const item::sizing sizing_level = ccb::domains::items::get_sizing( it, rt->u() );

    if( sizing_level == item::sizing::human_sized_small_char ) {
        return _( " (too big)" );
    } else if( sizing_level == item::sizing::big_sized_small_char ) {
        return _( " (huge!)" );
    } else if( sizing_level == item::sizing::human_sized_big_char ||
               sizing_level == item::sizing::small_sized_human_char ) {
        return _( " (too small)" );
    } else if( sizing_level == item::sizing::small_sized_big_char ) {
        return _( " (tiny!)" );
    } else if( !it.has_flag( flag_FIT ) && it.has_flag( flag_VARSIZE ) ) {
        return _( " (poor fit)" );
    }
    return {};
}

std::string filthy( item const &it, unsigned int /* quantity */,
                    segment_bitset const &/* segments */ )
{
    if( it.is_filthy() ) {
        return _( " (filthy)" );
    }
    return {};
}

std::string tags( item const &it, unsigned int /* quantity */,
                  segment_bitset const &/* segments */ )
{
    std::string ret;
    if( it.is_gun() && ( it.has_flag( flag_COLLAPSED_STOCK ) || it.has_flag( flag_FOLDED_STOCK ) ) ) {
        ret += _( " (folded)" );
    }
    if( it.has_flag( flag_RADIO_MOD ) ) {
        ret += _( " (radio:" );
        if( it.has_flag( flag_RADIOSIGNAL_1 ) ) {
            ret += pgettext( "The radio mod is associated with the [R]ed button.", "R)" );
        } else if( it.has_flag( flag_RADIOSIGNAL_2 ) ) {
            ret += pgettext( "The radio mod is associated with the [B]lue button.", "B)" );
        } else if( it.has_flag( flag_RADIOSIGNAL_3 ) ) {
            ret += pgettext( "The radio mod is associated with the [G]reen button.", "G)" );
        } else {
            debugmsg( "Why is the radio neither red, blue, nor green?" );
            ret += "?)";
        }
    }
    if( it.active && ( it.has_flag( flag_WATER_EXTINGUISH ) || it.has_flag( flag_LITCIG ) ) ) {
        ret += _( " (lit)" );
    }
    return ret;
}

std::string vars( item const &it, unsigned int /* quantity */,
                  segment_bitset const &/* segments */ )
{
    std::string ret;
    if( it.has_var( "NANOFAB_ITEM_ID" ) ) {
        if( it.has_flag( flag_NANOFAB_TEMPLATE_SINGLE_USE ) ) {
            //~ Single-use descriptor for nanofab templates. %s = name of resulting item. The leading space is intentional.
            ret += string_format( _( " (SINGLE USE %s)" ),
                                  item::nname( itype_id( it.get_var( "NANOFAB_ITEM_ID" ) ) ) );
        }
        ret += string_format( " (%s)", item::nname( itype_id( it.get_var( "NANOFAB_ITEM_ID" ) ) ) );
    }

    if( it.has_var( "snippet_file" ) ) {
        std::string has_snippet = it.get_var( "snippet_file" );
        if( has_snippet == "has" ) {
            std::optional<translation> snippet_name =
                SNIPPET.get_name_by_id( snippet_id( it.get_var( "local_files_simple_snippet_id" ) ) );
            if( snippet_name ) {
                ret += string_format( " (%s)", snippet_name->translated() );
            }
        } else {
            ret += _( " (uninteresting)" );
        }
    }

    if( it.has_var( "map_cache" ) ) {
        std::string has_map_cache = it.get_var( "map_cache" );
        if( has_map_cache == "read" ) {
            ret += _( " (read)" );
        }
    }

    const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it );
    if( rt != nullptr && rt->primary_avatar() != nullptr &&
        ccb::domains::items::already_used_by_player( it, rt->u() ) ) {
        ret += _( " (used)" );
    }
    if( it.has_flag( flag_IS_UPS ) && it.get_var( "cable" ) == "plugged_in" ) {
        ret += _( " (plugged in)" );
    }
    return ret;
}


std::string traits( item const &it, unsigned int /* quantity */,
                    segment_bitset const &/* segments */ )
{
    std::string ret;
    if( it.has_flag( flag_GENE_TECH ) && it.template_traits.size() == 1 ) {
        if( it.has_flag( flag_NANOFAB_TEMPLATE_SINGLE_USE ) ) {
            //~ Single-use descriptor for nanofab templates. %s = name of resulting item. The leading space is intentional.
            ret += string_format( _( " (SINGLE USE %s)" ), it.template_traits.front()->name() );
        } else {
            ret += string_format( " (%s)", it.template_traits.front()->name() );
        }
    }
    return ret;

}

std::string segment_broken( item const &it, unsigned int /* quantity */,
                            segment_bitset const &/* segments */ )
{
    if( it.is_broken() ) {
        return _( " (broken)" );
    }
    return {};
}

std::string cbm_status( item const &it, unsigned int /* quantity */,
                        segment_bitset const &/* segments */ )
{
    if( ccb::domains::items::is_bionic( it ) && !it.has_flag( flag_NO_PACKED ) ) {
        if( !it.has_flag( flag_NO_STERILE ) ) {
            return _( " (sterile)" );
        }
        return _( " (packed)" );
    }
    return {};
}

std::string ups( item const &it, unsigned int /* quantity */,
                 segment_bitset const &/* segments */ )
{
    if( it.is_tool() && it.has_flag( flag_USE_UPS ) ) {
        return _( " (UPS)" );
    }
    return {};
}

std::string wetness( item const &it, unsigned int /* quantity */,
                     segment_bitset const &/* segments */ )
{
    if( ( it.wetness > 0 ) || it.has_flag( flag_WET ) ) {
        return _( " (wet)" );
    }
    return {};
}

std::string active( item const &it, unsigned int /* quantity */,
                    segment_bitset const &/* segments */ )
{
    if( it.active && ( !ccb::domains::items::has_temperature( it ) || it.type->countdown_interval > 0_seconds ) &&
        !string_ends_with( it.typeId().str(), "_on" ) ) {
        // Usually the items whose ids end in "_on" have the "active" or "on" string already contained
        // in their name, also food is active while it rots.
        // However, food that's being processed passively still get the string.
        return _( " (active)" );
    }
    return {};
}
std::string activity_occupany( item const &it, unsigned int /* quantity */,
                               segment_bitset const &/* segments */ )
{
    if( it.has_var( "activity_var" ) ) {
        // Usually the items whose ids end in "_on" have the "active" or "on" string already contained
        // in their name, also food is active while it rots.
        return _( " (in use)" );
    }
    // Direct mark only, so a container is not labelled for what it holds.
    if( const craft_reservation_index *const idx =
            try_get_craft_reservations( tname_world_or_legacy( it ) ) ) {
        if( idx->is_reserved_uid( it.uid().get_value() ) ) {
            return _( " (in use)" );
        }
    }
    return {};
}


std::string sealed( item const &it, unsigned int /* quantity */,
                    segment_bitset const &/* segments */ )
{
    if( ccb::domains::items::all_pockets_sealed( it ) ) {
        return _( " (sealed)" );
    } else if( ccb::domains::items::any_pockets_sealed( it ) ) {
        return _( " (part sealed)" );
    }
    return {};
}

std::string post_asterisk( item const &it, unsigned int /* quantity */,
                           segment_bitset const &/* segments */ )
{
    if( it.is_favorite &&
        options_manager::get_option<std::string>( DynamicDataLoader::get_instance().options(),
                "ASTERISK_POSITION" ) == "suffix" ) {
        return _( " *" );
    }
    return {};
}

std::string weapon_mods( item const &it, unsigned int /* quantity */,
                         segment_bitset const &/* segments */ )
{
    std::string modtext;
    if( ccb::domains::items::gunmod_find( it,  itype_barrel_small ) != nullptr ) {
        modtext += _( "sawn-off " );
    }
    if( it.is_gun() && it.has_flag( flag_REMOVED_STOCK ) ) {
        modtext += _( "pistol " );
    }
    if( it.has_flag( flag_DIAMOND ) ) {
        modtext += pgettext( "Adjective, as in diamond katana", "diamond " );
    }
    return modtext;
}

std::string relic_charges( item const &it, unsigned int /* quantity */,
                           segment_bitset const &/* segments */ )
{
    if( it.is_relic() && it.relic_data->max_charges() > 0 && it.relic_data->charges_per_use() > 0 ) {
        return string_format( " (%d/%d)", it.relic_data->charges(), it.relic_data->max_charges() );
    }
    return {};
}

std::string category( item const &it, unsigned int quantity,
                      segment_bitset const &segments )
{
    const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it );
    const nc_color &color = ( segments[tname::segments::FOOD_PERISHABLE] && it.is_food() &&
                              rt != nullptr && rt->primary_avatar() != nullptr )
                            ? ccb::domains::items::color_in_inventory( it, &rt->u() )
                            : c_magenta;
    return colorize( ccb::domains::items::get_category_of_contents( it ).name_noun( quantity ), color );
}

std::string ememory( item const &it, unsigned int /* quantity */,
                     segment_bitset const &/* segments */ )
{
    if( ccb::domains::items::is_estorage( it ) && !it.is_broken() ) {
        if( ccb::domains::items::is_browsed( it ) ) {
            units::ememory remain_mem = ccb::domains::items::remaining_ememory( it );
            units::ememory total_mem = ccb::domains::items::total_ememory( it );
            double ratio = static_cast<double>( remain_mem.value() ) / static_cast<double>( total_mem.value() );
            nc_color ememory_color;
            if( ratio > 0.66f ) {
                ememory_color = c_light_green;
            } else if( ratio > 0.33f ) {
                ememory_color = c_yellow;
            } else {
                ememory_color = c_light_red;
            }
            std::string out_of = remain_mem == total_mem ? units::display( remain_mem ) :
                                 string_format( "%s/%s", units::display( remain_mem ), units::display( total_mem ) );
            return string_format( _( " (%s free)" ), colorize( out_of, ememory_color ) );
        } else {
            return colorize( _( " (unbrowsed)" ), c_dark_gray );
        }
    }
    return {};
}

// function type that prints an element of tname::segments
using decl_f_print_segment = std::string( item const &it, unsigned int quantity,
    segment_bitset const &segments );
constexpr size_t num_segments = static_cast<size_t>( tname::segments::last_segment );

constexpr std::array<decl_f_print_segment *, num_segments> get_segs_array()
{
    using namespace ccb::internal::item_tname_split;
    std::array<decl_f_print_segment *, num_segments> arr{};
    arr[static_cast<size_t>( tname::segments::FAULTS ) ] = ccb::internal::item_tname_split::faults;
    arr[static_cast<size_t>( tname::segments::FAULTS_SUFFIX ) ] = faults_suffix;
    arr[static_cast<size_t>( tname::segments::DIRT ) ] = dirt_symbol;
    arr[static_cast<size_t>( tname::segments::OVERHEAT ) ] = overheat_symbol;
    arr[static_cast<size_t>( tname::segments::FAVORITE_PRE ) ] = pre_asterisk;
    arr[static_cast<size_t>( tname::segments::DURABILITY ) ] = durability;
    arr[static_cast<size_t>( tname::segments::WHEEL_DIAMETER ) ] = wheel_diameter;
    arr[static_cast<size_t>( tname::segments::BURN ) ] = burn;
    arr[static_cast<size_t>( tname::segments::WEAPON_MODS ) ] = weapon_mods;
    arr[static_cast<size_t>( tname::segments::CUSTOM_ITEM_PREFIX )] = custom_item_prefix;
    arr[static_cast<size_t>( tname::segments::TYPE ) ] = label;
    arr[static_cast<size_t>( tname::segments::CATEGORY ) ] = category;
    arr[static_cast<size_t>( tname::segments::CUSTOM_ITEM_SUFFIX )] = custom_item_suffix;
    arr[static_cast<size_t>( tname::segments::MODS ) ] = mods;
    arr[static_cast<size_t>( tname::segments::CRAFT ) ] = craft;
    arr[static_cast<size_t>( tname::segments::WHITEBLACKLIST ) ] = wbl_mark;
    arr[static_cast<size_t>( tname::segments::CHARGES ) ] = noop;
    arr[static_cast<size_t>( tname::segments::FOOD_TRAITS ) ] = food_traits;
    arr[static_cast<size_t>( tname::segments::FOOD_STATUS ) ] = food_status;
    arr[static_cast<size_t>( tname::segments::FOOD_IRRADIATED ) ] = food_irradiated;
    arr[static_cast<size_t>( tname::segments::TEMPERATURE ) ] = temperature;
    arr[static_cast<size_t>( tname::segments::LOCATION_HINT ) ] = location_hint;
    arr[static_cast<size_t>( tname::segments::LOCATION_PRECISE_CLOSEST_CITY ) ] = location_closest_city;
    arr[static_cast<size_t>( tname::segments::CLOTHING_SIZE ) ] = clothing_size;
    arr[static_cast<size_t>( tname::segments::ETHEREAL ) ] = ethereal;
    arr[static_cast<size_t>( tname::segments::FILTHY ) ] = filthy;
    arr[static_cast<size_t>( tname::segments::BROKEN ) ] = segment_broken;
    arr[static_cast<size_t>( tname::segments::CBM_STATUS ) ] = cbm_status;
    arr[static_cast<size_t>( tname::segments::UPS ) ] = ups;
    arr[static_cast<size_t>( tname::segments::TRAITS ) ] = traits;
    arr[static_cast<size_t>( tname::segments::TAGS ) ] = tags;
    arr[static_cast<size_t>( tname::segments::VARS ) ] = vars;
    arr[static_cast<size_t>( tname::segments::WETNESS ) ] = wetness;
    arr[static_cast<size_t>( tname::segments::ACTIVE ) ] = active;
    arr[static_cast<size_t>( tname::segments::ACTIVITY_OCCUPANCY ) ] = activity_occupany;
    arr[static_cast<size_t>( tname::segments::SEALED ) ] = sealed;
    arr[static_cast<size_t>( tname::segments::FAVORITE_POST ) ] = post_asterisk;
    arr[static_cast<size_t>( tname::segments::RELIC ) ] = relic_charges;
    arr[static_cast<size_t>( tname::segments::LINK ) ] = noop;
    arr[static_cast<size_t>( tname::segments::TECHNIQUES ) ] = noop;
    arr[static_cast<size_t>( tname::segments::CONTENTS ) ] = contents;
    arr[static_cast<size_t>( tname::segments::EMEMORY )] = ememory;

    return arr;
}
constexpr bool all_segments_have_printers()
{
    for( decl_f_print_segment *printer : get_segs_array() ) {
        if( printer == nullptr ) {
            return false;
        }
    }
    return true;
}
} // namespace

static_assert( all_segments_have_printers(),
               "every element of tname::segments (up to tname::segments::last_segment) "
               "must map to a printer in segs_array" );


namespace io
{
template<>
std::string enum_to_string<tname::segments>( tname::segments seg )
{
    switch( seg ) {
        // *INDENT-OFF*
        case tname::segments::FAULTS: return "FAULTS";
        case tname::segments::FAULTS_SUFFIX: return "FAULTS_SUFFIX";
        case tname::segments::DIRT: return "DIRT";
        case tname::segments::OVERHEAT: return "OVERHEAT";
        case tname::segments::FAVORITE_PRE: return "FAVORITE_PRE";
        case tname::segments::DURABILITY: return "DURABILITY";
        case tname::segments::WHEEL_DIAMETER: return "WHEEL_DIAMETER";
        case tname::segments::BURN: return "BURN";
        case tname::segments::WEAPON_MODS: return "WEAPON_MODS";
        case tname::segments::CUSTOM_ITEM_PREFIX: return "CUSTOM_ITEM_PREFIX";
        case tname::segments::TYPE: return "TYPE";
        case tname::segments::CATEGORY: return "CATEGORY";
        case tname::segments::CUSTOM_ITEM_SUFFIX: return "CUSTOM_ITEM_SUFFIX";
        case tname::segments::MODS: return "MODS";
        case tname::segments::CRAFT: return "CRAFT";
        case tname::segments::WHITEBLACKLIST: return "WHITEBLACKLIST";
        case tname::segments::CHARGES: return "CHARGES";
        case tname::segments::FOOD_TRAITS: return "FOOD_TRAITS";
        case tname::segments::FOOD_STATUS: return "FOOD_STATUS";
        case tname::segments::FOOD_IRRADIATED: return "FOOD_IRRADIATED";
        case tname::segments::TEMPERATURE: return "TEMPERATURE";
        case tname::segments::LOCATION_HINT: return "LOCATION_HINT";
        case tname::segments::LOCATION_PRECISE_CLOSEST_CITY: return "LOCATION_PRECISE_CLOSEST_CITY";
        case tname::segments::CLOTHING_SIZE: return "CLOTHING_SIZE";
        case tname::segments::ETHEREAL: return "ETHEREAL";
        case tname::segments::FILTHY: return "FILTHY";
        case tname::segments::BROKEN: return "BROKEN";
        case tname::segments::CBM_STATUS: return "CBM_STATUS";
        case tname::segments::UPS: return "UPS";
        case tname::segments::TAGS: return "TAGS";
        case tname::segments::VARS: return "VARS";
        case tname::segments::WETNESS: return "WETNESS";
        case tname::segments::ACTIVE: return "ACTIVE";
        case tname::segments::ACTIVITY_OCCUPANCY: return "ACTIVITY_OCCUPANCY";
        case tname::segments::SEALED: return "SEALED";
        case tname::segments::FAVORITE_POST: return "FAVORITE_POST";
        case tname::segments::RELIC: return "RELIC";
        case tname::segments::LINK: return "LINK";
        case tname::segments::TECHNIQUES: return "TECHNIQUES";
        case tname::segments::CONTENTS: return "CONTENTS";
        case tname::segments::last_segment: return "last_segment";
        case tname::segments::VARIANT: return "VARIANT";
        case tname::segments::COMPONENTS: return "COMPONENTS";
        case tname::segments::CORPSE: return "CORPSE";
        case tname::segments::CONTENTS_FULL: return "CONTENTS_FULL";
        case tname::segments::CONTENTS_ABREV: return "CONTENTS_ABBREV";
        case tname::segments::CONTENTS_COUNT: return "CONTENTS_COUNT";
        case tname::segments::FOOD_PERISHABLE: return "FOOD_PERISHABLE";
        case tname::segments::EMEMORY: return "EMEMORY";
        case tname::segments::last: return "last";
        default:
        // *INDENT-ON*
            break;
    }
    return {};
}

} // namespace io

namespace
{

constexpr tname::segments fixed_pos_segments = tname::segments::CONTENTS;
static_assert( fixed_pos_segments <= tname::segments::last_segment );

using tname_array = std::array<int, static_cast<std::size_t>( fixed_pos_segments )>;
struct segment_order {
    constexpr explicit segment_order( tname_array const &arr_ ) : arr( &arr_ ) {};
    constexpr bool operator()( tname::segments lhs, tname::segments rhs ) const {
        return arr->at( static_cast<std::size_t>( lhs ) ) <
               arr->at( static_cast<std::size_t>( rhs ) );
    }

    tname_array const *arr;
};

std::optional<std::size_t> str_to_segment_idx( std::string const &str )
{
    if( std::optional<tname::segments> ret = io::string_to_enum_optional<tname::segments>( str );
        ret && ret < fixed_pos_segments ) {

        return static_cast<std::size_t>( *ret );
    }

    return {};
}

} // namespace
struct ccb::domains::registries::tname_segment_cache_state {
    tname::tname_set tns;
    int lang_ver = INVALID_LANGUAGE_VERSION;
};

namespace tname
{
std::string print_segment( tname::segments segment, item const &it, unsigned int quantity,
                           segment_bitset const &segments )
{
    static std::array<decl_f_print_segment *, num_segments> const arr = get_segs_array();
    std::size_t const idx = static_cast<std::size_t>( segment );
    return ( *arr.at( idx ) )( it, quantity, segments );
}

tname_set const &get_tname_set()
{
    ccb::domains::registries::tname_segment_cache_state &cache =
        DynamicDataLoader::get_instance()
        .domain_state<ccb::domains::registries::tname_segment_cache_state>();
    if( int const cur_lang_ver = detail::get_current_language_version();
        cache.lang_ver != cur_lang_ver ) {
        cache.lang_ver = cur_lang_ver;
        cache.tns.clear();
        for( std::size_t i = 0; i < static_cast<std::size_t>( fixed_pos_segments ); i++ ) {
            cache.tns.emplace_back( static_cast<tname::segments>( i ) );
        }

        //~ You can use this string to change the order of item name segments. The default order is:
        //~ FAULTS DIRT OVERHEAT FAVORITE_PRE DURABILITY WHEEL_DIAMETER BURN WEAPON_MODS
        //~ CUSTOM_ITEM_PREFIX TYPE CATEGORY CUSTOM_ITEM_SUFFIX MODS CRAFT WHITEBLACKLIST CHARGES
        //~ FOOD_TRAITS FOOD_STATUS FOOD_IRRADIATED TEMPERATURE LOCATION_HINT CLOTHING_SIZE ETHEREAL
        //~ FILTHY BROKEN CBM_STATUS UPS TAGS VARS WETNESS ACTIVE SEALED FAVORITE_POST RELIC LINK
        //~ TECHNIQUES
        //~ --
        //~ refer to io::enum_to_string<tname::segments> for an updated list
        std::string order_i18n( _( "tname_segments_order" ) );
        if( order_i18n != "tname_segments_order" ) {
            std::stringstream ss( order_i18n );
            std::istream_iterator<std::string> begin( ss );
            std::istream_iterator<std::string> end;
            std::vector<std::string> tokens( begin, end );

            tname_array tna;
            tna.fill( 999 );
            int cur_order = 0;
            for( std::string const &s : tokens ) {
                if( std::optional<std::size_t> idx = str_to_segment_idx( s ); idx ) {
                    tna[*idx] = cur_order++;
                } else {
                    DebugLog( D_WARNING, D_MAIN ) << "Ignoring tname segment " << std::quoted( s ) << std::endl;
                }
            }

            std::stable_sort( cache.tns.begin(), cache.tns.end(), segment_order( tna ) );
        }
        for( std::size_t i = static_cast<std::size_t>( fixed_pos_segments );
             i < static_cast<std::size_t>( tname::segments::last_segment ); i++ ) {
            cache.tns.emplace_back( static_cast<tname::segments>( i ) );
        }
    }

    return cache.tns;
}
} // namespace tname
