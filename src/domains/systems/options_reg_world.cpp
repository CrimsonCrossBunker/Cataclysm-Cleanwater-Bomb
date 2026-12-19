#include "domains/systems/options.h"

#include <string>

#include "domains/systems/translations.h"

namespace
{

void add_world_default_map_and_spawns( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "CITY_SIZE", page_id, to_translation( "Size of cities" ),
             to_translation( "A number determining how large cities are.  A higher number means larger cities.  0 disables cities, roads and any scenario requiring a city start." ),
             0, 16, 8 );
    mgr.add( "CITY_SPACING", page_id, to_translation( "City spacing" ),
             to_translation( "A number determining how far apart cities are.  A higher number means cities are further apart.  Warning, small numbers lead to very slow mapgen." ),
             0, 8, 4 );
    mgr.add( "SPAWN_DENSITY", page_id, to_translation( "Spawn rate scaling factor" ),
             to_translation( "A scaling factor that determines density of monster spawns.  A higher number means more monsters." ),
             0.0, 50.0, 1.0, 0.1 );
    mgr.add( "ITEM_SPAWNRATE", page_id, to_translation( "Item spawn scaling factor" ),
             to_translation( "A scaling factor that determines density of item spawns.  A higher number means more items." ),
             0.01, 10.0, 1.0, 0.01 );
    mgr.add( "NPC_SPAWNTIME", page_id, to_translation( "Random NPC spawn time" ),
             to_translation( "Baseline average number of days between random NPC spawns.  Average duration goes up with the number of NPCs already spawned.  A higher number means fewer NPCs.  Set to 0 days to disable random NPCs." ),
             0.0, 100.0, 4.0, 0.01 );
    mgr.add( "EVOLUTION_INVERSE_MULTIPLIER", page_id,
             to_translation( "Monster evolution slowdown" ),
             to_translation( "A multiplier for the time between monster upgrades.  For example a value of 2.00 would cause evolution to occur at half speed.  Set to 0.00 to turn off monster upgrades." ),
             0.0, 100, 1.0, 0.01 );
}

void add_world_default_monsters( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "MONSTER_SPEED", page_id, to_translation( "Monster speed" ),
             to_translation( "Determines the movement rate of monsters.  A higher value increases monster speed and a lower reduces it.  Requires world reset." ),
             1, 1000, 100, options_manager::COPT_NO_HIDE, "%i%%" );
    mgr.add( "MONSTER_RESILIENCE", page_id, to_translation( "Monster resilience" ),
             to_translation( "Determines how much damage monsters can take.  A higher value makes monsters more resilient and a lower makes them more flimsy.  Requires world reset." ),
             1, 1000, 100, options_manager::COPT_NO_HIDE, "%i%%" );
    mgr.add( "EGG_LAYING_SPEED", page_id, to_translation( "Egg-laying speed" ),
             to_translation( "Multiplier for the rate at which creatures lay eggs.  0.5 is half as fast as default, 2.0 is twice as fast, and 0.0 disables egg laying.  This does not affect creatures that give birth to live young." ),
             0.0f, 100.0f, 1.0f, 0.1f );
    mgr.add( "LIVE_BIRTH_SPEED", page_id, to_translation( "Live-birth speed" ),
             to_translation( "Multiplier for the rate at which creatures give birth to live young.  0.5 is half as fast as default, 2.0 is twice as fast, and 0.0 disables live births.  This does not affect creatures that lay eggs." ),
             0.0f, 100.0f, 1.0f, 0.1f );
}

void add_world_default_time( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "SEASON_LENGTH", page_id, to_translation( "Season length" ),
             to_translation( "Season length, in days.  Warning: Very little other than the duration of seasons scales with this value, so adjusting it may cause nonsensical results." ),
             14, 127, 91 );
    mgr.add( "CONSTRUCTION_SCALING", page_id, to_translation( "Construction scaling" ),
             to_translation( "Sets the time of construction in percents.  '50' is two times faster than default, '200' is two times longer.  '0' automatically scales construction time to match the world's season length." ),
             0, 1000, 100 );
    mgr.add( "ETERNAL_SEASON", page_id, to_translation( "Eternal season" ),
             to_translation( "If true, keep the initial season for ever." ), false );
    mgr.add( "ETERNAL_TIME_OF_DAY", page_id, to_translation( "Day/night cycle" ),
             to_translation( "Day/night cycle settings.  'Normal' sets a normal cycle.  'Eternal Day' sets eternal day.  'Eternal Night' sets eternal night." ), {
        { "normal", to_translation( "Normal" ) },
        { "day", to_translation( "Eternal Day" ) },
        { "night", to_translation( "Eternal Night" ) }
    }, "normal" );
}

void add_world_default_crops_and_misc( options_manager &mgr, const std::string &page_id,
                                       const bool crops )
{
    if( crops ) {
        mgr.add( "CROP_GROWTH_SPEED", page_id, to_translation( "Crop growth speed" ),
                 to_translation( "Multiplier for crop growth speed.  Higher values make crops grow faster." ),
                 0.1f, 10.0f, 1.0f, 0.1f, options_manager::COPT_NO_HIDE, "%.1f" );
        mgr.add( "CROP_HARVEST_MULTIPLIER", page_id, to_translation( "Crop harvest yield" ),
                 to_translation( "Multiplier for the number of crops harvested from a plant." ),
                 0.1f, 10.0f, 1.0f, 0.1f, options_manager::COPT_NO_HIDE, "%.1f" );
        mgr.add( "CROP_WATER_CONSUMPTION", page_id, to_translation( "Crop water consumption" ),
                 to_translation( "Multiplier for daily water consumption of irrigated crops.  Higher values make crops thirstier." ),
                 0.1f, 10.0f, 1.0f, 0.1f, options_manager::COPT_NO_HIDE, "%.1f" );
        mgr.add( "CROP_OVERGROWN_ENABLED", page_id,
                 to_translation( "Crops can wither from overgrowth" ),
                 to_translation( "If true, mature crops will eventually become overgrown and wither if not harvested." ),
                 true );
        return;
    }
    mgr.add( "MAX_ITEM_IN_SQUARE", page_id, to_translation( "Max item in square" ),
             to_translation( "How many items could place in one tile." ), 4096, 99999, 8192 );
    mgr.add( "DEFAULT_TILE_VOLUME", page_id, to_translation( "Default tile volume (L)" ),
             to_translation( "How many liters of item could place in one tile." ), 1000, 3000, 1000 );
    mgr.add( "PICKUP_RANGE", page_id, to_translation( "Pickup range" ),
             to_translation( "Items on the map that are at most this distance from the player are considered available for crafting and other purposes." ),
             1, 20, 6 );
    mgr.add( "FACTION_TERRITORY_CHECKS", page_id,
             to_translation( "Faction territory permission checks" ),
             to_translation( "If true, actions performed without permission in another faction's territory may require confirmation and reduce faction relations.  If false, these territory checks are skipped." ),
             false );
    mgr.add( "BLACK_ROAD", page_id, to_translation( "Surrounded start" ),
             to_translation( "If true, spawn zombies at shelters.  Makes the starting game a lot harder." ),
             false );
}

void add_world_default_trailing( options_manager &mgr )
{
    mgr.add_empty_line( "world_default" );
    mgr.add( "RAD_MUTATION", "world_default", to_translation( "Mutations by radiation" ),
             to_translation( "If true, radiation causes the player to mutate." ), true );
    mgr.add_empty_line( "world_default" );
    mgr.add( "CHARACTER_POINT_POOLS", "world_default", to_translation( "Character point pools" ),
             to_translation( "Allowed point pools for character generation." ), {
        { "any", to_translation( "Any" ) },
        { "multi_pool", to_translation( "Legacy Multipool" ) },
        { "story_teller", to_translation( "Survivor" ) }
    }, "any" );
    mgr.add_empty_line( "world_default" );
    mgr.add( "META_PROGRESS", "world_default", to_translation( "Meta Progression" ),
             to_translation( "Will you need to complete certain achievements to enable certain scenarios "
                             "and professions?  Achievements of saved characters from any world will be "
                             "checked.  Disabling this will spoil factions and situations you may otherwise "
                             "stumble upon naturally while playing.  Some scenarios are frustrating for the "
                             "uninitiated, and some professions skip portions of the game's content.  If "
                             "new to the game, meta progression will help you be introduced to mechanics at "
                             "a reasonable pace." ), true );
    mgr.add_empty_line( "world_default" );
    mgr.add( "DEFAULT_REGION", "world_default", to_translation( "Default region type" ),
             to_translation( "(WIP feature) Determines terrain, shops, plants, and more.  Set by total-conversion mods; leave as \"default\" unless you know the id of an installed region." ),
             "default", 60 );
}

void add_world_default_top_groups( options_manager &mgr )
{
    mgr.add_option_group( "world_default", options_manager::Group( "game_world_opts",
            to_translation( "Game world options" ),
            to_translation( "Options regarding game world.  These are also configurable via sliders on the basic creation screen." ) ),
                          [&]( const std::string & page_id ) {
        add_world_default_map_and_spawns( mgr, page_id );
    } );
    mgr.add_empty_line( "world_default" );
    mgr.add_option_group( "world_default", options_manager::Group( "character_progression_opts",
            to_translation( "Character progression options" ),
            to_translation( "Options regarding character skill progression." ) ),
                          [&]( const std::string & page_id ) {
        mgr.add( "SKILL_TRAINING_SPEED", page_id, to_translation( "Skill training speed" ),
                 to_translation( "Scales experience gained from practicing skills and reading books.  0.5 is half as fast as default, 2.0 is twice as fast, 0.0 disables skill training except for NPC training." ),
                 0.0, 100.0, 1.0, 0.1 );
    } );
    mgr.add_empty_line( "world_default" );
    mgr.add_option_group( "world_default", options_manager::Group( "monster_props_opts",
            to_translation( "Monster properties options" ),
            to_translation( "Options regarding monster properties." ) ),
                          [&]( const std::string & page_id ) {
        add_world_default_monsters( mgr, page_id );
    } );
    mgr.add_empty_line( "world_default" );
    mgr.add_option_group( "world_default", options_manager::Group( "spawn_time_opts",
            to_translation( "World time options" ),
            to_translation( "Options regarding the passage of time in the world." ) ),
                          [&]( const std::string & page_id ) {
        add_world_default_time( mgr, page_id );
    } );
}

void add_debug_occlusion_group( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "PREVENT_OCCLUSION", page_id, to_translation( "Handle occlusion by high sprites" ),
             to_translation( "Draw walls normal (Off), retracted/transparent (On), or automatically retracting/transparent near player (Auto)." ), {
        { 0, to_translation( "Off" ) },
        { 1, to_translation( "On" ) },
        { 2, to_translation( "Auto" ) }
    }, 2, 2 );
    mgr.add( "PREVENT_OCCLUSION_TRANSP", page_id,
             to_translation( "Prevent occlusion via transparency" ),
             to_translation( "Prevent occlusion by using semi-transparent sprites." ), true );
    mgr.add( "PREVENT_OCCLUSION_RETRACT", page_id,
             to_translation( "Prevent occlusion via retraction" ),
             to_translation( "Prevent occlusion by retracting high sprites." ), true );
    mgr.add( "PREVENT_OCCLUSION_MIN_DIST", page_id,
             to_translation( "Minimum distance for auto occlusion handling" ),
             to_translation( "Minimum distance for auto occlusion handling.  Values above zero overwrite tileset settings." ),
             0.0, 60.0, 0.0, 0.1 );
    mgr.add( "PREVENT_OCCLUSION_MAX_DIST", page_id,
             to_translation( "Maximum distance for auto occlusion handling" ),
             to_translation( "Maximum distance for auto occlusion handling.  Values above zero overwrite tileset settings." ),
             0.0, 60.0, 0.0, 0.1 );
}

} // namespace

void options_manager::add_options_performance()
{
    add( "SUBMAP_PREFETCH_DISTANCE", "performance",
         to_translation( "Submap prefetch distance" ),
         to_translation( "How many submaps beyond the reality bubble's leading edge to read "
                         "from disk on a background thread while moving, so crossing a chunk "
                         "boundary stutters less.  0 disables prefetching.  Only the player's "
                         "own z-level is prefetched, and reads are served nearest-first, so "
                         "higher values mainly cost background I/O, not main-thread time." ),
         0, 6, 2 );
#if defined(TILES)
    add( "RENDER_PREPARATION_WORKERS", "performance",
         to_translation( "Render preparation workers" ),
         to_translation( "Prepare large map views using the shared worker pool.  "
                         "Small views stay serial.  0 keeps all preparation serial.  "
                         "Requires a restart." ),
         0, 4, 0 );
#endif
    add( "VISION_PREPARATION_WORKERS", "performance",
         to_translation( "Visibility calculation workers" ),
         to_translation( "Use the shared worker pool for expensive visibility updates.  "
                         "Small updates and multiplayer stay serial.  "
                         "0 disables workers.  Requires a restart." ),
         0, 4, 0 );
    add( "AI_REACHABILITY_WORKERS", "performance",
         to_translation( "Monster reachability preparation workers" ),
         to_translation( "Prepare reachability checks for monsters.  "
                         "0 calculates on demand; 1 prepares on the main thread; "
                         "2 to 4 allow parallel preparation using the shared worker pool.  "
                         "Multiplayer keeps on-demand calculation.  "
                         "Requires a restart." ),
         0, 4, 0 );
    add( "MULTITHREADING_ENABLED", "performance",
         to_translation( "Legacy multithreading" ),
         to_translation( "Enable legacy parallel work and the custom shared pool size.  "
                         "AI, visibility and render preparation have separate options and "
                         "can use workers even when this is off.  Requires a restart." ),
         false );
    add( "THREAD_POOL_WORKERS", "performance",
         to_translation( "Shared worker pool size" ),
         to_translation( "Number of shared compute workers when legacy multithreading is enabled.  "
                         "When it is off, independently enabled preparations share up to 4 workers.  "
                         "0 = auto (one fewer than the available hardware threads).  "
                         "Lower this to reserve capacity for other programs.  Requires a restart." ),
         0, 64, 0 );
    add( "FRAME_RATE_LIMIT", "performance",
         to_translation( "Frame rate limit" ),
         to_translation( "Target frame rate for smooth animations and camera panning.  "
                         "Auto matches the current display refresh rate on desktop." ),
#if defined(__ANDROID__)
    {
        { "60", to_translation( "60 FPS" ) },
        { "30", to_translation( "30 FPS (power saver)" ) },
        { "auto", to_translation( "Auto (display refresh)" ) },
        { "120", to_translation( "120 FPS" ) },
        { "unlimited", to_translation( "Unlimited" ) }
    },
         "60",
#else
    {
        { "auto", to_translation( "Auto (display refresh)" ) },
        { "30", to_translation( "30 FPS" ) },
        { "60", to_translation( "60 FPS" ) },
        { "120", to_translation( "120 FPS" ) },
        { "unlimited", to_translation( "Unlimited" ) }
    },
         "auto",
#endif
         options_manager::COPT_CURSES_HIDE );
    add( "PERF_OVERLAY", "performance",
         to_translation( "Performance overlay" ),
         to_translation( "Show FPS, frame time bar, phase breakdown, and recent stutter spikes in the top-right corner." ),
         false, options_manager::COPT_CURSES_HIDE );
}

void options_manager::add_options_world_default()
{
    add( "WORLD_END", "world_default", to_translation( "World end handling" ),
         to_translation( "Handling of game world when last character dies." ), {
        { "reset", to_translation( "Reset" ) },
        { "delete", to_translation( "Delete" ) },
        { "query", to_translation( "Query" ) },
        { "keep", to_translation( "Keep" ) }
    }, "reset" );
    add( "WORLD_MAP_GENERATION", "world_default", to_translation( "Map generation" ),
         to_translation( "Choose the default surface map for a new world. North America uses real geography. "
                         "Classic random generates terrain and settlements procedurally. "
                         "Custom regions and pregenerated maps supplied by mods take precedence." ), {
        { "north_america", to_translation( "North America" ) },
        { "classic_random", to_translation( "Classic random" ) }
    }, "north_america" );
    add_empty_line( "world_default" );
    add_world_default_top_groups( *this );
    add_empty_line( "world_default" );
    add_option_group( "world_default", Group( "crop_opts", to_translation( "Crop options" ),
            to_translation( "Options regarding crop growth, harvest yield and water consumption." ) ),
                      [this]( const std::string & page_id ) {
        add_world_default_crops_and_misc( *this, page_id, true );
    } );
    add_empty_line( "world_default" );
    add_option_group( "world_default", Group( "misc_worlddef_opts", to_translation( "Misc options" ),
            to_translation( "Miscellaneous options." ) ),
                      [this]( const std::string & page_id ) {
        add_world_default_crops_and_misc( *this, page_id, false );
    } );
    add_world_default_trailing( *this );
}

void options_manager::add_options_debug()
{
    add( "DEBUG_DIFFICULTIES", "debug", to_translation( "Show values for character creation" ),
         to_translation( "In character creation will show the underlying value that is used to determine difficulty." ),
         false );
    add_empty_line( "debug" );
    add_option_group( "debug", Group( "occlusion_opts", to_translation( "Occlusion options" ),
                                      to_translation( "Options regarding occlusion." ) ),
                      [this]( const std::string & page_id ) {
        add_debug_occlusion_group( *this, page_id );
    } );
    add_empty_line( "debug" );
#ifndef NO_STALE_DATA_WARN
    add( "WARN_ON_MODIFIED", "debug", to_translation( "Warn if file integrity check fails" ),
         to_translation( "This option controls whether the game will warn when it detects that the game's data has been modified." ),
         true );
    add_empty_line( "debug" );
#endif
    add( "SKIP_VERIFICATION", "debug", to_translation( "Skip verification step during loading" ),
         to_translation( "If enabled, this skips the JSON verification step during loading.  This may give a faster loading time, but risks JSON errors not being caught until runtime." ),
#if defined(EMSCRIPTEN)
         true
#else
         false
#endif
       );
    add_empty_line( "debug" );
    add( "NO_ERROR_POPUP", "debug", to_translation( "No error popup" ),
         to_translation( "If enabled, debug message won't popup on the screen." ), false );
}
