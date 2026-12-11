#include "domains/crafting/quality_providers.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_types.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/flag.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/items/visitable.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"

static const flag_id json_flag_DEBUG_ONLY( "DEBUG_ONLY" );

namespace
{

// Stand-in tools of furniture, vehicle parts, camps and bionics.  They cannot be found as
// items, and their descriptions are placeholders.
bool is_fake_tool( const itype &type )
{
    return type.has_flag( flag_PSEUDO ) || type.has_flag( json_flag_DEBUG_ONLY );
}

std::string intrinsic_source_name( const intrinsic_quality_source &src,
                                   const Character &crafter )
{
    switch( src.owner ) {
        case intrinsic_quality_source::owner_kind::bionic:
            if( const std::optional<bionic *> bio = crafter.find_bionic_by_uid( src.bio_uid ) ) {
                return ( *bio )->info().name.translated();
            }
            break;
        case intrinsic_quality_source::owner_kind::mutation:
            return crafter.mutation_name( src.mut );
        case intrinsic_quality_source::owner_kind::body_part:
            return src.bp->name.translated();
        case intrinsic_quality_source::owner_kind::last:
            break;
    }
    return std::string();
}

} // namespace

quality_provider_list list_quality_providers( const quality_requirement &qr,
        const temp_crafting_inventory &inv, const Character &crafter )
{
    quality_provider_list result;
    for( const intrinsic_quality_source &src :
         ccb::domains::character::intrinsic_quality_sources( crafter, qr.type, qr.level ) ) {
        const std::string name = intrinsic_source_name( src, crafter );
        if( !name.empty() ) {
            result.intrinsic.insert( name );
        }
    }

    std::set<itype_id> own_tools;
    for( const item &it : ccb::domains::character::crafting_pseudo_items( crafter ) ) {
        own_tools.insert( it.typeId() );
    }

    // Same walk and measure as has_provider_quality, so this list agrees with the
    // requirement's color in the crafting menu.
    std::map<std::string, quality_provider> nearby_by_name;
    std::set<itype_id> nearby_types;
    inv.visit_items( [&]( item * node, item * ) {
        const int level = provider_quality_level( *node, qr.type, &crafter, true );
        if( level < qr.level ) {
            return VisitResponse::NEXT;
        }
        const std::set<std::string> &sources = inv.pseudo_sources( *node );
        std::string name;
        if( !sources.empty() ) {
            name = enumerate_as_string( sources, enumeration_conjunction::none );
        } else if( own_tools.count( node->typeId() ) &&
                   ( node->has_flag( flag_PSEUDO ) || is_fake_tool( *node->type ) ) ) {
            // The crafter's bionic and trait tools, listed under "Provided by" instead.
            return VisitResponse::NEXT;
        } else {
            name = node->type_name();
            nearby_types.insert( node->typeId() );
        }
        const auto found = nearby_by_name.emplace( name,
                           quality_provider{ name, level, node->typeId() } );
        found.first->second.level = std::max( found.first->second.level, level );
        return VisitResponse::NEXT;
    } );

    result.nearby.reserve( nearby_by_name.size() );
    for( const auto &entry : nearby_by_name ) {
        result.nearby.push_back( entry.second );
    }

    for( const itype *type : item_controller->all() ) {
        if( nearby_types.count( type->get_id() ) || is_fake_tool( *type ) ||
            item_is_blacklisted( type->get_id() ) ) {
            continue;
        }
        const auto plain = type->qualities.find( qr.type );
        if( plain != type->qualities.end() && plain->second.level >= qr.level ) {
            result.others.push_back( { type->nname( 1 ), plain->second.level, type->get_id() } );
            continue;
        }
        const auto charged = type->charged_qualities.find( qr.type );
        if( charged != type->charged_qualities.end() && charged->second.level >= qr.level ) {
            //~ Item name in the list of items with a tool quality. %s: item name.
            result.others.push_back( { string_format( _( "%s (needs charges)" ), type->nname( 1 ) ),
                                       charged->second.level, type->get_id() } );
        }
    }

    const auto by_name = []( const quality_provider & a, const quality_provider & b ) {
        return localized_compare( a.name, b.name );
    };
    std::sort( result.nearby.begin(), result.nearby.end(), by_name );
    std::sort( result.others.begin(), result.others.end(), by_name );
    return result;
}
