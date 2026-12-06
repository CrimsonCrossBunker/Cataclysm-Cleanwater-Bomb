#include "domains/worldgen/overmap_debug.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/string_id.h"
#include "domains/systems/translations.h"

namespace om_debug
{

void export_raw_noise( const std::string &filename, const om_noise::om_noise_layer &noise,
                       int width, int height )
{
    std::ofstream testfile;
    testfile.open( std::filesystem::u8path( filename ), std::ofstream::trunc );
    testfile << "P2" << std::endl;
    testfile << width << " " << height << std::endl;
    testfile << "255" << std::endl;

    for( int y = 0; y < height; y++ ) {
        for( int x = 0; x < width; x++ ) {
            if( x == width / 2 && y == width / 2 ) {
                testfile << 255 << " ";
            } else {
                testfile << static_cast<int>( noise.noise_at( {x, y} ) * 255 ) << " ";
            }
        }
        testfile << std::endl;
    }

    testfile.close();
}

void export_interpreted_noise(
    const std::string &filename, const om_noise::om_noise_layer &noise, int width, int height,
    float threshold, bool invert )
{
    std::ofstream testfile;
    testfile.open( std::filesystem::u8path( filename ), std::ofstream::trunc );
    testfile << "P2" << std::endl;
    testfile << width << " " << height << std::endl;
    testfile << "255" << std::endl;

    // invert swaps what is empty and what is full
    const int full = invert ? 0 : 255;
    const int empty = invert ? 255 : 0;
    for( int y = 0; y < height; y++ ) {
        for( int x = 0; x < width; x++ ) {
            if( invert ^ ( noise.noise_at( {x, y} ) > threshold ) ) {
                testfile << full << " ";
            } else {
                testfile << empty << " ";
            }
        }
        testfile << std::endl;
    }

    testfile.close();
}

} // namespace om_debug
