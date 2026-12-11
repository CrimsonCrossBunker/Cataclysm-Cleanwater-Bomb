#include "legacy_frontends/menus/quality_providers_ui.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/crafting/quality_providers.h"
#include "domains/crafting/requirements.h"
#include "domains/items/flag.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"

namespace
{

const flag_id json_flag_DEBUG_ONLY( "DEBUG_ONLY" );

bool is_fake_tool( const itype &type )
{
    return type.has_flag( flag_PSEUDO ) || type.has_flag( json_flag_DEBUG_ONLY );
}

void add_provider_group( uilist &menu, std::vector<itype_id> &entry_types,
                         const std::string &indent, const std::string &header,
                         const std::vector<quality_provider> &providers )
{
    if( providers.empty() ) {
        return;
    }
    menu.addentry_col( static_cast<int>( entry_types.size() ), false, -1,
                       indent + header, std::string() );
    entry_types.push_back( itype_id::NULL_ID() );
    for( const quality_provider &entry : providers ) {
        menu.addentry_col( static_cast<int>( entry_types.size() ), true, -1,
                           indent + "  " + entry.name, std::to_string( entry.level ) );
        entry_types.push_back( entry.type );
    }
}

void populate_quality_provider_menu( uilist &menu, std::vector<itype_id> &entry_types,
                                     const std::vector<quality_requirement> &alternatives,
                                     const temp_crafting_inventory &inv,
                                     const Character &crafter )
{
    const bool several = alternatives.size() > 1;
    const std::string indent = several ? "  " : "";
    for( const quality_requirement &qr : alternatives ) {
        if( several ) {
            menu.addentry_col( static_cast<int>( entry_types.size() ), false, -1,
                               qr.to_string(), std::string() );
            entry_types.push_back( itype_id::NULL_ID() );
        }
        const quality_provider_list found = list_quality_providers( qr, inv, crafter );
        if( found.intrinsic.empty() && found.nearby.empty() && found.others.empty() ) {
            menu.addentry_col( static_cast<int>( entry_types.size() ), false, -1,
                               indent + _( "No item has this quality." ), std::string() );
            entry_types.push_back( itype_id::NULL_ID() );
            continue;
        }
        if( !found.intrinsic.empty() ) {
            //~ %1$s: crafter name ("you" for the player),
            //~ %2$s: list of the crafter's bionics, mutations or body parts.
            const std::string provided = string_format(
                                             _( "Provided by %1$s: %2$s" ),
                                             crafter.disp_name(),
                                             enumerate_as_string( found.intrinsic ) );
            menu.addentry_col( static_cast<int>( entry_types.size() ), false, -1,
                               indent + provided, std::string() );
            entry_types.push_back( itype_id::NULL_ID() );
        }
        add_provider_group( menu, entry_types, indent, _( "Within crafting range:" ), found.nearby );
        add_provider_group( menu, entry_types, indent, _( "Other items:" ), found.others );
    }
}

void show_provider_item_info( const itype_id &type_id, const Character &crafter )
{
    const item it( type_id, calendar::now( crafter.world() ), -1, crafter.world() );
    std::vector<iteminfo> info;
    std::vector<iteminfo> dummy;
    ccb::domains::items::info( it, true, info, crafter.world() );
    item_info_data data( it.tname(), it.type_name(), info, dummy );
    data.handle_scrolling = true;
    data.arrow_scrolling = true;
    const int info_width = std::min( static_cast<int>( ImGui::GetMainViewport()->Size.x /
                                     ImGui::CalcTextSize( "X" ).x ), 80 );
    const int info_height = static_cast<int>( ImGui::GetMainViewport()->Size.y /
                            ImGui::GetTextLineHeightWithSpacing() );
    iteminfo_window info_window( data, point::north_west, info_width, info_height );
    info_window.execute();
}

} // namespace

void show_quality_providers( const std::vector<quality_requirement> &alternatives,
                             const temp_crafting_inventory &inv, const Character &crafter )
{
    if( alternatives.empty() ) {
        return;
    }
    uilist menu;
    std::vector<itype_id> entry_types;
    populate_quality_provider_menu( menu, entry_types, alternatives, inv, crafter );

    menu.settext( alternatives.size() > 1 ? _( "Any one of these qualities is enough:" ) :
                  alternatives.front().to_string() );
    while( true ) {
        menu.query();
        if( menu.ret < 0 || menu.ret >= static_cast<int>( entry_types.size() ) ) {
            return;
        }
        const itype_id &selected = entry_types[menu.ret];
        if( selected.is_null() || is_fake_tool( *selected ) ) {
            continue;
        }
        show_provider_item_info( selected, crafter );
    }
}
