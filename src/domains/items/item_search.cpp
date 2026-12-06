#include "domains/items/item_search.h"

#include <array>
#include <cctype>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/creatures/monster.h"
#include "domains/systems/math_parser_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_debug_item_search( "debug_item_search" );

static std::pair<std::string, std::string> get_both( std::string_view a );

template<typename Unit, size_t N>
static std::function< bool( const item & )> can_contain_filter( std::string_view hint,
        std::string_view filter, Unit max, const std::array<std::pair<std::string_view, Unit>, N> &units,
        const std::function<item( itype *, Unit u )> &set_function )
{
    // TODO: LAMBDA_NORETURN_CLANG21x1 can be replaced with [[noreturn]] once we switch to C++23 on all compilers
    auto const error = [hint, filter]( char const *, size_t /* offset */ ) LAMBDA_NORETURN_CLANG21x1 {
        throw math::runtime_error( _( string_format( hint, filter ) ) );
    };
    // Start at max. On convert failure: results are empty and user knows it is unusable.
    Unit uni = max;
    try {
        uni = detail::read_from_json_string_common<Unit>( filter, units, error );
    } catch( math::runtime_error &err ) {
        // TODO notify the user about err.what().
    }
    // copy the debug item template (itype), put it on heap so the itype pointer doesn't move
    // TODO unique_ptr
    std::shared_ptr<itype> filtered_fake_itype = std::make_shared<itype>
            ( *item_controller->find_template( itype_debug_item_search ) );
    item filtered_fake_item = set_function( filtered_fake_itype.get(), uni );
    // pass to keep filtered_fake_itype valid until lambda capture is destroyed (while item is needed)
    return [filtered_fake_itype, filtered_fake_item]( const item & i ) {
        return ccb::domains::items::can_contain( i,  filtered_fake_item ).success();
    };
}

namespace
{

std::function<bool( const item & )> make_bodypart_filter( const std::string &filter )
{
    std::unordered_set<bodypart_id> filtered_bodyparts;
    std::unordered_set<sub_bodypart_id> filtered_sub_bodyparts;
    for( const body_part &bp : all_body_parts ) {
        const bodypart_str_id &bp_str_id = convert_bp( bp );
        if( lcmatch( body_part_name( bp_str_id, 1 ), filter )
            || lcmatch( body_part_name( bp_str_id, 2 ), filter ) ) {
            filtered_bodyparts.insert( bp_str_id->id );
        }
        for( const sub_bodypart_str_id &sbp : bp_str_id->sub_parts ) {
            if( lcmatch( sbp->name.translated(), filter )
                || lcmatch( sbp->name_multiple.translated(), filter ) ) {
                filtered_sub_bodyparts.insert( sbp->id );
            }
        }
    }
    return [filtered_bodyparts, filtered_sub_bodyparts]( const item & i ) {
        return std::any_of( filtered_bodyparts.begin(), filtered_bodyparts.end(),
        [&i]( const bodypart_id & bp ) {
            return ccb::domains::items::covers( i,  bp );
        } )
        || std::any_of( filtered_sub_bodyparts.begin(), filtered_sub_bodyparts.end(),
        [&i]( const sub_bodypart_id & sbp ) {
            return ccb::domains::items::covers( i,  sbp );
        } );
    };
}

std::function<bool( const item & )> make_layer_filter( const std::string &filter )
{
    std::unordered_set<layer_level> filtered_layers;
    for( layer_level layer = layer_level( 0 ); layer != layer_level::NUM_LAYER_LEVELS; ++layer ) {
        if( lcmatch( ccb::domains::items::layer_to_string( layer ), filter ) ) {
            filtered_layers.insert( layer );
        }
    }
    return [filtered_layers]( const item & i ) {
        const std::vector<layer_level> layers = ccb::domains::items::get_layer( i );
        return std::any_of( layers.begin(), layers.end(), [&filtered_layers]( layer_level l ) {
            return filtered_layers.count( l );
        } );
    };
}

std::function<bool( const item & )> make_size_contain_filter( char flag, const std::string &filter )
{
    switch( flag ) {
        case 'L':
            return can_contain_filter<units::length>(
                       "Failed to convert '%s' to length.\nValid examples:\n122 cm\n1101mm\n2   meter",
            filter, units::length::max(), units::length_units, []( itype * typ, units::length len ) {
                typ->longest_side = len;
                item itm( typ );
                itm.set_flag( flag_HARD );
                return itm;
            } );
        case 'V':
            return can_contain_filter<units::volume>(
                       "Failed to convert '%s' to volume.\nValid examples:\n750 ml\n4L",
            filter, units::volume::max(), units::volume_units, []( itype * typ, units::volume vol ) {
                typ->volume = vol;
                return item( typ );
            } );
        case 'M':
            return can_contain_filter<units::mass>(
                       "Failed to convert '%s' to mass.\nValid examples:\n12 mg\n400g\n25  kg",
            filter, units::mass::max(), units::mass_units, []( itype * typ, units::mass mas ) {
                typ->weight = mas;
                return item( typ );
            } );
        default:
            return {};
    }
}

std::function<bool( const item & )> make_metadata_item_filter( char flag,
        const std::string &filter, const ccb::sim::WorldRuntime *world )
{
    switch( flag ) {
        // disassembled components
        case 'd':
            return [filter]( const item & i ) {
                const auto &components = ccb::domains::items::get_uncraft_components( i );
                for( const item_comp &component : components ) {
                    if( lcmatch( component.to_string(), filter ) ) {
                        return true;
                    }
                }
                return false;
            };
        // item notes
        case 'n':
            return [filter]( const item & i ) {
                const std::string note = i.get_var( "item_note" );
                return !note.empty() && lcmatch( note, filter );
            };
        // item flags, must type in whole flag string name(case insensitive) so as to avoid revealing hidden flags.
        case 'f':
            return [filter]( const item & i ) {
                std::string flag_filter = filter;
                transform( flag_filter.begin(), flag_filter.end(), flag_filter.begin(), ::toupper );
                const flag_id fsearch( flag_filter );
                if( fsearch.is_valid() ) {
                    return i.has_flag( fsearch );
                } else {
                    return false;
                }
            };
        // by book skill
        case 's':
            return [filter, world]( const item & i ) {
                const ccb::sim::WorldRuntime *const resolved =
                    world != nullptr ? world : i.runtime_state().world;
                if( resolved != nullptr && resolved->primary_avatar() != nullptr &&
                    resolved->u().has_identified( i.typeId() ) ) {
                    return lcmatch( ccb::domains::items::get_book_skill( i ), filter );
                }
                return false;
            };
        default:
            return {};
    }
}

} // namespace

std::function<bool( const item & )> basic_item_filter( std::string filter )
{
    return basic_item_filter( std::move( filter ), nullptr );
}

std::function<bool( const item & )> basic_item_filter( std::string filter,
        const ccb::sim::WorldRuntime *world )
{
    size_t colon;
    char flag = '\0';
    if( ( colon = filter.find( ':' ) ) != std::string::npos ) {
        if( colon >= 1 ) {
            flag = filter[colon - 1];
            filter = filter.substr( colon + 1 );
        }
    }
    switch( flag ) {
        // category
        case 'c':
            return [filter]( const item & i ) {
                return lcmatch( ccb::domains::items::get_category_of_contents( i ).name_header(), filter );
            };
        // material
        case 'm':
            return [filter]( const item & i ) {
                return std::any_of( i.made_of().begin(), i.made_of().end(),
                [&filter]( const std::pair<material_id, int> &mat ) {
                    return lcmatch( mat.first->name(), filter );
                } );
            };
        // qualities
        case 'q':
            return [filter]( const item & i ) {
                return i.type->has_any_quality( filter );
            };
        // both
        case 'b':
            return [filter, world]( const item & i ) {
                auto pair = get_both( filter );
                return item_filter_from_string( pair.first, world )( i )
                       && item_filter_from_string( pair.second, world )( i );
            };
        case 'd':
        case 'n':
        case 'f':
        case 's':
            return make_metadata_item_filter( flag, filter, world );
        case 'L':
        case 'V':
        case 'M':
            return make_size_contain_filter( flag, filter );
        case 'v':
            return make_bodypart_filter( filter );
        case 'e':
            return make_layer_filter( filter );
        // by name
        default:
            return [filter]( const item & a ) {
                return lcmatch( remove_color_tags( a.tname() ), filter );
            };
    }
}

std::function<bool( const item & )> item_filter_from_string( const std::string &filter )
{
    return item_filter_from_string( filter, nullptr );
}

std::function<bool( const item & )> item_filter_from_string( const std::string &filter,
        const ccb::sim::WorldRuntime *world )
{
    return filter_from_string<item>( filter, [world]( const std::string & f ) {
        return basic_item_filter( f, world );
    } );
}

std::pair<std::string, std::string> get_both( std::string_view a )
{
    size_t split_mark = a.find( ';' );
    return std::pair( std::string( a.substr( 0, split_mark ) ),
                      std::string( a.substr( split_mark + 1 ) ) );
}

std::function<bool( const Creature & )> creature_filter_from_string(
    const std::string &filter )
{
    return filter_from_string<Creature>( filter, basic_creature_filter );
}

std::function<bool( const Creature & )> basic_creature_filter( std::string filter )
{
    size_t colon;
    char flag = '\0';
    if( ( colon = filter.find( ':' ) ) != std::string::npos ) {
        if( colon >= 1 ) {
            flag = filter[colon - 1];
            filter = filter.substr( colon + 1 );
        }
    }

    switch( flag ) {
        default:
            return [filter]( const Creature & a ) {
                const std::string name = a.stack_display_name();
                return lcmatch( remove_color_tags( name ), filter );
            };
    }
}

std::function<bool( const map_data_common_t & )> terfurn_filter_from_string(
    const std::string &filter )
{
    return filter_from_string<map_data_common_t>( filter, basic_terfurn_filter );
}

std::function<bool( const map_data_common_t & )> basic_terfurn_filter( std::string filter )
{
    size_t colon;
    char flag = '\0';
    if( ( colon = filter.find( ':' ) ) != std::string::npos ) {
        if( colon >= 1 ) {
            flag = filter[colon - 1];
            filter = filter.substr( colon + 1 );
        }
    }

    switch( flag ) {
        default:
            return [filter]( const map_data_common_t &a ) {
                return lcmatch( remove_color_tags( a.name() ), filter );
            };
    }
}
