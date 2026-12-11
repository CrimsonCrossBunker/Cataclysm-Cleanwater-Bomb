#include "legacy_frontends/sdl/sdl_gpu_options.h"

#if defined(TILES) || defined(SDL_SOUND)

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/options.h"
#include "domains/systems/translations.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
#endif

int GetNumGPUDrivers()
{
    return SDL_GetNumGPUDrivers();
}

const char *GetGPUDriverName( const int index )
{
    const char *name = SDL_GetGPUDriver( index );
    return name ? name : "";
}

#if defined(TILES)

std::optional<std::string> gpu_backend_hint( const std::string &option_value,
        const bool env_override )
{
    if( env_override || option_value.empty() || option_value == "auto" ) {
        return std::nullopt;
    }
    return option_value;
}

std::vector<options_manager::id_and_option> cata_tiles::build_gpu_backend_list()
{
    static const std::map<std::string, translation> known_names = {
        { "direct3d12", to_translation( "GPU backend", "Direct3D 12" ) },
        { "metal", to_translation( "GPU backend", "Metal" ) },
        { "vulkan", to_translation( "GPU backend", "Vulkan" ) },
    };
    std::vector<options_manager::id_and_option> backends = {
        { "auto", to_translation( "GPU backend", "Automatic" ) }
    };
    const int num_drivers = GetNumGPUDrivers();
    for( int i = 0; i < num_drivers; i++ ) {
        const std::string name = GetGPUDriverName( i );
        if( name.empty() ) {
            continue;
        }
        const auto known = known_names.find( name );
        backends.emplace_back( name, known != known_names.end() ? known->second : no_translation( name ) );
    }
    return backends;
}

#endif // TILES

#endif // TILES || SDL_SOUND
