#include "domains/systems/color.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

void color_manager::clear()
{
    name_map.clear();
    inverted_map.clear();
    for( color_manager::color_struct &entry : color_array ) {
        entry.name.clear();
        entry.name_custom.clear();
        entry.name_invert_custom.clear();
    }
}

bool color_manager::save_custom() const
{
    const cata_path savefile = PATH_INFO::custom_colors();

    return write_to_file( savefile.generic_u8string(), [&](
    std::ostream & fout ) {
        JsonOut jsout( fout );
        serialize( jsout );
    }, _( "custom colors" ) );
}

void color_manager::load_custom( const cata_path &sPath )
{
    const cata_path file = sPath.empty() ? PATH_INFO::custom_colors() : sPath;

    read_from_file_optional_json( file, [this]( const JsonArray & jsonin ) {
        deserialize( jsonin );
    } );
    finalize(); // Need to finalize regardless of success
}

void color_manager::serialize( JsonOut &json ) const
{
    json.start_array();
    for( const color_struct &entry : color_array ) {
        if( !entry.name_custom.empty() || !entry.name_invert_custom.empty() ) {
            json.start_object();

            json.member( "name", id_to_name( entry.col_id ) );
            json.member( "custom", entry.name_custom );
            json.member( "invertcustom", entry.name_invert_custom );

            json.end_object();
        }
    }

    json.end_array();
}

void color_manager::deserialize( const JsonArray &ja )
{
    for( JsonObject joColors : ja ) {
        const std::string name = joColors.get_string( "name" );
        const std::string name_custom = joColors.get_string( "custom" );
        const std::string name_invert_custom = joColors.get_string( "invertcustom" );

        color_id id = name_to_id( name );
        auto &entry = color_array[id];

        if( !name_custom.empty() ) {
            entry.name_custom = name_custom;
        }

        if( !name_invert_custom.empty() ) {
            entry.name_invert_custom = name_invert_custom;
        }
    }
}

static constexpr int CATA_A_BLINK = 0x00000800;
static constexpr int CATA_A_BOLD  = 0x00002000;
static constexpr int CATA_A_COLOR = 0x03fe0000;

nc_color nc_color::from_color_pair_index( const int index )
{
    return nc_color( ( index << 17 ) & CATA_A_COLOR, index );
}

int nc_color::to_color_pair_index() const
{
    return ( attribute_value & CATA_A_COLOR ) >> 17;
}

nc_color nc_color::bold() const
{
    return nc_color( attribute_value | CATA_A_BOLD, index );
}

bool nc_color::is_bold() const
{
    return attribute_value & CATA_A_BOLD;
}

nc_color nc_color::blink() const
{
    return nc_color( attribute_value | CATA_A_BLINK, index );
}

bool nc_color::is_blink() const
{
    return attribute_value & CATA_A_BLINK;
}
