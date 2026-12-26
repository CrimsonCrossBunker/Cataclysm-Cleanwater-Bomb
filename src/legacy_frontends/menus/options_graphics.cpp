#include "domains/systems/options.h"

#include <algorithm>
#include <string>
#include <vector>

#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"

#if defined(TILES)
    #include "legacy_frontends/render25d/render25d_options.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
#endif

namespace
{
void add_graphics_core_anim_options( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "ANIMATIONS", page_id, to_translation( "Animations" ),
             to_translation( "If true, will display enabled animations." ), true );
    mgr.add( "ANIMATION_RAIN", page_id, to_translation( "Rain animation" ),
             to_translation( "If true, will display weather animations." ), true );
    mgr.get_option( "ANIMATION_RAIN" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "ANIMATION_PROJECTILES", page_id, to_translation( "Projectile animation" ),
             to_translation( "If true, will display animations for projectiles like bullets, arrows, and thrown items." ),
             true );
    mgr.get_option( "ANIMATION_PROJECTILES" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "ANIMATION_PROJECTILES_ASYNC", page_id, to_translation( "Asynchronous projectiles" ),
             to_translation( "If true, projectile animations play in the background and the game continues immediately after a shot, so many units firing in one turn no longer stutter frame-by-frame.  The animation lags slightly behind the game state (damage is resolved before the bullet visually lands).  If false, each shot blocks until its animation finishes." ),
             true );
    mgr.get_option( "ANIMATION_PROJECTILES_ASYNC" ).setPrerequisite( "ANIMATION_PROJECTILES" );

    mgr.add( "BULLETS_AS_LASERS", page_id, to_translation( "Draw bullets as lines" ),
             to_translation( "If true, projectiles are drawn as a line of images along their whole flight path, and the animation lasts only one frame." ),
             true );
    mgr.get_option( "BULLETS_AS_LASERS" ).setPrerequisite( "ANIMATION_PROJECTILES" );

    mgr.add( "ANIMATION_SCT", page_id, to_translation( "SCT animation" ),
             to_translation( "If true, will display scrolling combat text animations." ), true );
    mgr.get_option( "ANIMATION_SCT" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "ANIMATION_SCT_USE_FONT", page_id, to_translation( "SCT with Unicode font" ),
             to_translation( "If true, will display scrolling combat text with Unicode font." ), true );
    mgr.get_option( "ANIMATION_SCT_USE_FONT" ).setPrerequisite( "ANIMATION_SCT" );

    mgr.add( "ANIMATION_DELAY", page_id, to_translation( "Animation delay" ),
             to_translation( "The amount of time to pause between animation frames in ms." ), 0, 100, 10 );
    mgr.get_option( "ANIMATION_DELAY" ).setPrerequisite( "ANIMATIONS" );
}

void add_graphics_creature_anim_options( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "CREATURE_MOVE_ANIM", page_id, to_translation( "Creature movement animation" ),
             to_translation( "If true, creatures (including you) visually glide from tile to tile when they move, instead of snapping instantly." ),
             false, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_MOVE_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "PLAYER_MOVE_ANIM", page_id, to_translation( "Player movement animation" ),
             to_translation( "If true, your own movement glide plays.  Turn this off to keep other creatures' movement animation while leaving yourself unanimated." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "PLAYER_MOVE_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "PLAYER_ATTACK_ANIM", page_id, to_translation( "Player attack animation" ),
             to_translation( "If true, your own attack lunge plays.  Turn this off to keep other creatures' attack animation while leaving yourself unanimated." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "PLAYER_ATTACK_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "PLAYER_HIT_ANIM", page_id, to_translation( "Player hit animation" ),
             to_translation( "If true, your own got-hit reaction plays.  Turn this off to keep other creatures' hit animation while leaving yourself unanimated." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "PLAYER_HIT_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "CREATURE_MOVE_ANIM_TIME", page_id, to_translation( "Creature movement animation time" ),
             to_translation( "Time in milliseconds a creature takes to glide across one tile.  Lower is faster." ),
             50, 2000, 500, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_MOVE_ANIM_TIME" ).setPrerequisite( "CREATURE_MOVE_ANIM" );

    mgr.add( "CREATURE_MOVE_ANIM_CURVE", page_id, to_translation( "Creature movement animation curve" ),
    to_translation( "Interpolation used for the glide.  Smooth eases in and out; parabola adds a symmetric vertical hop; leap hovers over the origin then drops quickly onto the destination." ), {
        { "smooth", to_translation( "Smooth" ) },
        { "parabola", to_translation( "Parabola" ) },
        { "leap", to_translation( "Leap" ) }
    }, "parabola", options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_MOVE_ANIM_CURVE" ).setPrerequisite( "CREATURE_MOVE_ANIM" );

    mgr.add( "CREATURE_MOVE_ANIM_FPS", page_id, to_translation( "Creature animation framerate" ),
             to_translation( "Target redraw rate (frames per second) while a creature is gliding, bouncing from a hit, or lunging in an attack.  Higher is smoother but uses more CPU/GPU.  Shared by all creature animations." ),
             15, 144, 60, options_manager::COPT_CURSES_HIDE );

    mgr.add( "CREATURE_HIT_ANIM", page_id, to_translation( "Creature hit animation" ),
             to_translation( "If true, a creature (including you) pops up and falls back down when it takes a hit." ),
             false, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_HIT_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "CREATURE_HIT_ANIM_TIME", page_id, to_translation( "Creature hit animation time" ),
             to_translation( "Time in milliseconds of the pop-and-fall bounce when a creature is hit.  Lower is faster." ),
             50, 2000, 300, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_HIT_ANIM_TIME" ).setPrerequisite( "CREATURE_HIT_ANIM" );

    mgr.add( "CREATURE_HIT_ANIM_CURVE", page_id, to_translation( "Creature hit animation style" ),
    to_translation( "Bounce pops the creature straight up and drops it back down.  Knockback shoves it away from the attacker and back.  Knockback falls back to bounce when the attacker's direction is unknown (traps, fire, etc.)." ), {
        { "bounce", to_translation( "Bounce" ) },
        { "knockback", to_translation( "Knockback" ) }
    }, "bounce", options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_HIT_ANIM_CURVE" ).setPrerequisite( "CREATURE_HIT_ANIM" );

    mgr.add( "CREATURE_ATTACK_ANIM", page_id, to_translation( "Creature attack animation" ),
             to_translation( "If true, a creature (including you) lunges toward its target and back when it makes a melee attack." ),
             false, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_ATTACK_ANIM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "CREATURE_ATTACK_ANIM_TIME", page_id, to_translation( "Creature attack animation time" ),
             to_translation( "Time in milliseconds of the lunge-and-return when a creature makes a melee attack.  Lower is faster." ),
             50, 2000, 250, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "CREATURE_ATTACK_ANIM_TIME" ).setPrerequisite( "CREATURE_ATTACK_ANIM" );

    mgr.add( "SCREEN_SHAKE", page_id, to_translation( "Screen shake on loud sounds" ),
             to_translation( "If true, loud nearby sounds such as explosions shake the screen." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SCREEN_SHAKE" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "SCREEN_SHAKE_THRESHOLD", page_id, to_translation( "Screen shake threshold" ),
             to_translation( "Minimum loudness heard at your position (sound volume minus distance) before the screen shakes.  Higher means only louder or closer blasts shake the view." ),
             0, 200, 30, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SCREEN_SHAKE_THRESHOLD" ).setPrerequisite( "SCREEN_SHAKE" );

    mgr.add( "SCREEN_SHAKE_INTENSITY", page_id, to_translation( "Screen shake intensity" ),
             to_translation( "Scales how far the screen shakes, as a percentage.  0 disables the shake while leaving it enabled." ),
             0, 200, 100, options_manager::COPT_CURSES_HIDE, "%i%%" );
    mgr.get_option( "SCREEN_SHAKE_INTENSITY" ).setPrerequisite( "SCREEN_SHAKE" );

    mgr.add( "SMOOTH_CAMERA", page_id, to_translation( "Smooth camera movement" ),
             to_translation( "If true, smoothly glides the 2D map and overmap camera instead of snapping tile-by-tile." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SMOOTH_CAMERA" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "SMOOTH_CAMERA_TIME", page_id, to_translation( "Smooth camera damping time" ),
             to_translation( "Damping time constant in milliseconds for smooth camera panning.  Lower is snappier; higher is softer." ),
             15, 250, 55, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SMOOTH_CAMERA_TIME" ).setPrerequisite( "SMOOTH_CAMERA" );

    mgr.add( "SMOOTH_ENTITIES", page_id, to_translation( "Smooth entity and vehicle movement" ),
             to_translation( "If true, smoothly glides you, creatures, and vehicles at 60fps using continuous exponential motion synced with the camera (replaces hop-style creature movement while enabled)." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SMOOTH_ENTITIES" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "SMOOTH_ZOOM", page_id, to_translation( "Smooth zoom" ),
             to_translation( "If true, uses finer zoom steps and smoothly animates zoom transitions on the map and overmap." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SMOOTH_ZOOM" ).setPrerequisite( "ANIMATIONS" );

    mgr.add( "SMOOTH_ZOOM_TIME", page_id, to_translation( "Smooth zoom damping time" ),
             to_translation( "Damping time constant in milliseconds for smooth zoom transitions.  Lower is snappier; higher is softer." ),
             20, 300, 75, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "SMOOTH_ZOOM_TIME" ).setPrerequisite( "SMOOTH_ZOOM" );

    mgr.add( "BLINK_SPEED", page_id, to_translation( "Blinking effects speed" ),
             to_translation( "The speed of every blinking effects in ms." ), 100, 5000, 300 );
    mgr.add( "FORCE_REDRAW", page_id, to_translation( "Force redraw" ),
             to_translation( "If true, forces the game to redraw at least once per turn." ), true );
}

void add_graphics_anim_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "anim_opts",
                          to_translation( "Animation options" ),
                          to_translation( "Options regarding animations." ) ),
    [&]( const std::string & page_id ) {
        add_graphics_core_anim_options( mgr, page_id );
        add_graphics_creature_anim_options( mgr, page_id );
    } );
}

void add_graphics_ascii_and_term_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "ascii_opts",
                          to_translation( "ASCII graphic options" ),
                          to_translation( "Options regarding ASCII graphic." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ENABLE_ASCII_ART", page_id,
                 to_translation( "Enable ASCII art in item/monster descriptions" ),
                 to_translation( "If true, item and monster description will show a picture of the object in ASCII art when available." ),
                 true );
        mgr.add( "ENABLE_ASCII_TITLE", page_id,
                 to_translation( "Enable ASCII art on the title screen" ),
                 to_translation( "If true, shows an ASCII graphic on the title screen.  If false, shows a text-only title screen." ),
                 true );
        mgr.add( "SEASONAL_TITLE", page_id, to_translation( "Use seasonal title screen" ),
                 to_translation( "If true, the title screen will use the art appropriate for the season." ), true );
        mgr.get_option( "SEASONAL_TITLE" ).setPrerequisite( "ENABLE_ASCII_TITLE" );

        mgr.add( "ALT_TITLE", page_id, to_translation( "Alternative title screen frequency" ),
                 to_translation( "Set the probability of the alternate title screen appearing." ), 0, 100, 10 );
        mgr.get_option( "ALT_TITLE" ).setPrerequisite( "ENABLE_ASCII_TITLE" );
    } );

    mgr.add_empty_line( "graphics" );

    mgr.add_option_group( "graphics", options_manager::Group( "term_opts",
                          to_translation( "Terminal display options" ),
                          to_translation( "Options regarding terminal display." ) ),
    [&]( const std::string & page_id ) {
#if defined(__ANDROID__)
        mgr.add( "ANDROID_TERMINAL_SIZE", page_id, to_translation( "Terminal size" ),
                 to_translation( "Automatically match the terminal layout to the usable Android screen area.  Manual uses Terminal width and Terminal height instead." ),
        {
            { "auto", to_translation( "Automatic" ) },
            { "manual", to_translation( "Manual" ) }
        }, "auto" );
#endif
        mgr.add( "TERMINAL_X", page_id, to_translation( "Terminal width" ),
                 to_translation( "Set the size of the terminal along the X axis." ),
                 80, 960, 80, options_manager::COPT_POSIX_CURSES_HIDE );
        mgr.add( "TERMINAL_Y", page_id, to_translation( "Terminal height" ),
                 to_translation( "Set the size of the terminal along the Y axis." ),
                 24, 270, 24, options_manager::COPT_POSIX_CURSES_HIDE );
#if defined(__ANDROID__)
        mgr.get_option( "TERMINAL_X" ).setPrerequisite( "ANDROID_TERMINAL_SIZE", "manual" );
        mgr.get_option( "TERMINAL_Y" ).setPrerequisite( "ANDROID_TERMINAL_SIZE", "manual" );
#endif
    } );
}

void add_graphics_font_options( options_manager &mgr )
{
#if defined(TILES)
    mgr.add_option_group( "graphics", options_manager::Group( "font_params",
                          to_translation( "Font settings" ),
                          to_translation( "Font display settings.  To change font type or source file, edit fonts.json in config directory." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "FONT_BLENDING", page_id, to_translation( "Font blending" ),
                 to_translation( "If true, vector fonts may look better." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "FONT_WIDTH", page_id, to_translation( "Font width" ),
                 to_translation( "Set the font width.  Requires restart." ),
                 6, 100, 8, options_manager::COPT_CURSES_HIDE );
        mgr.add( "FONT_HEIGHT", page_id, to_translation( "Font height" ),
                 to_translation( "Set the font height.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "FONT_SIZE", page_id, to_translation( "Font size" ),
                 to_translation( "Set the font size.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "MAP_FONT_WIDTH", page_id, to_translation( "Map font width" ),
                 to_translation( "Set the map font width.  Requires restart." ),
                 6, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "MAP_FONT_HEIGHT", page_id, to_translation( "Map font height" ),
                 to_translation( "Set the map font height.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "MAP_FONT_SIZE", page_id, to_translation( "Map font size" ),
                 to_translation( "Set the map font size.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "OVERMAP_FONT_WIDTH", page_id, to_translation( "Overmap font width" ),
                 to_translation( "Set the overmap font width.  Requires restart." ),
                 6, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "OVERMAP_FONT_HEIGHT", page_id, to_translation( "Overmap font height" ),
                 to_translation( "Set the overmap font height.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "OVERMAP_FONT_SIZE", page_id, to_translation( "Overmap font size" ),
                 to_translation( "Set the overmap font size.  Requires restart." ),
                 8, 100, 16, options_manager::COPT_CURSES_HIDE );
        mgr.add( "USE_DRAW_ASCII_LINES_ROUTINE", page_id, to_translation( "SDL ASCII lines" ),
                 to_translation( "If true, use SDL ASCII line drawing routine instead of Unicode Line Drawing characters.  Use this option when your selected font doesn't contain necessary glyphs." ),
                 true, options_manager::COPT_CURSES_HIDE );

        const std::string lang = SystemLocale::Language( &mgr ).value_or( "" );
        mgr.add( "IMGUI_LOAD_CHINESE", page_id, to_translation( "Chinese glyph ranges in ImGui" ),
                 to_translation( "If true, ImGui will add glyphs of full Chinese, include zh_CN, zh_TW, ja. Use this option when your need all Chinese glyphs.  Requires restart." ),
                 ( lang == "zh_CN" || lang == "zh_TW" || lang == "ja" ), options_manager::COPT_CURSES_HIDE );
    } );
    mgr.add_empty_line( "graphics" );
#else
    ( void )mgr;
#endif
}

void add_graphics_tileset_options( options_manager &mgr,
                                   const std::vector<options_manager::id_and_option> &tilesets )
{
    mgr.add_option_group( "graphics", options_manager::Group( "tileset_opts",
                          to_translation( "Tileset options" ),
                          to_translation( "Options regarding tileset." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "USE_TILES", page_id, to_translation( "Use tiles" ),
                 to_translation( "If true, replaces some TTF rendered text with tiles." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "TILES", page_id, to_translation( "Choose tileset" ),
                 to_translation( "Choose the tileset you want to use." ),
                 tilesets, "UltimateCataclysm", options_manager::COPT_CURSES_HIDE );
        mgr.add( "USE_DISTANT_TILES", page_id, to_translation( "Use separate tileset for far" ),
                 to_translation( "If true, when very zoomed out you will use a separate tileset." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "DISTANT_TILES", page_id, to_translation( "Choose distant tileset" ),
                 to_translation( "Choose the tileset you want to use for far zoom." ),
                 tilesets, "UltimateCataclysm", options_manager::COPT_CURSES_HIDE );
        mgr.add( "CREATURE_OVERLAY_ICONS", page_id, to_translation( "Show overlay icons over creatures" ),
                 to_translation( "If true, show overlay icons over creatures such as effects, move mode and whether creatures can see the player." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "STATE_MODIFIERS", page_id, to_translation( "Character state modifiers" ),
                 to_translation( "If true, enables tileset-defined character sprite modifications based on movement state (crouching, running, etc.)." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "VEHICLE_EDIT_TILES", page_id, to_translation( "Graphical vehicle display" ),
                 to_translation( "If true, the vehicle interaction screen displays the vehicle layout using graphical tiles instead of ASCII symbols." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "VEHICLE_PART_COLOR", page_id, to_translation( "Vehicle part colors" ),
                 to_translation( "If true, vehicle parts are drawn tinted with their assigned or painted colors." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "USE_CHARACTER_PREVIEW", page_id, to_translation( "Character creation preview" ),
                 to_translation( "If true, the character creation screen shows a graphical preview of your character's appearance, including mutations." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "SWAP_ZOOM", page_id, to_translation( "Zoom Threshold" ),
                 to_translation( "Choose when you should swap tileset (lower is more zoomed out)." ),
                 1, 4, 2, options_manager::COPT_CURSES_HIDE );

        mgr.get_option( "TILES" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "USE_DISTANT_TILES" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "DISTANT_TILES" ).setPrerequisite( "USE_DISTANT_TILES" );
        mgr.get_option( "SWAP_ZOOM" ).setPrerequisite( "USE_DISTANT_TILES" );
        mgr.get_option( "CREATURE_OVERLAY_ICONS" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "STATE_MODIFIERS" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "VEHICLE_EDIT_TILES" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "VEHICLE_PART_COLOR" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "USE_CHARACTER_PREVIEW" ).setPrerequisite( "USE_TILES" );

        mgr.add( "USE_OVERMAP_TILES", page_id, to_translation( "Use tiles to display overmap" ),
                 to_translation( "If true, replaces some TTF-rendered text with tiles for overmap display." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "USE_OVERMAP_TILES" ).setPrerequisite( "USE_TILES" );

        std::vector<options_manager::id_and_option> om_tilesets = tilesets;
        om_tilesets.erase( std::remove_if( om_tilesets.begin(), om_tilesets.end(), []( const auto & it ) {
            static const std::string iso_suffix = "_iso";
            const std::string &id = it.first;
            return id.size() >= iso_suffix.size() &&
                   id.compare( id.size() - iso_suffix.size(), iso_suffix.size(), iso_suffix ) == 0;
        } ), om_tilesets.end() );
        mgr.add( "OVERMAP_TILES", page_id, to_translation( "Choose overmap tileset" ),
                 to_translation( "Choose the overmap tileset you want to use." ),
                 om_tilesets, "Larwick Overmap", options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "OVERMAP_TILES" ).setPrerequisite( "USE_OVERMAP_TILES" );
    } );
}

void add_graphics_render3d_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "render3d_opts",
                          to_translation( "3D renderer options" ),
                          to_translation( "Display options for the experimental 3D renderer.  Advanced visual effect toggles are shown only in 3D debug mode." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "RENDER3D_EXPERIMENTAL", page_id, to_translation( "Experimental 3D renderer" ),
                 to_translation( "If true, renders the map with an experimental 3D backend instead of the 2D tileset.  Requires the GPU renderer and a restart; falls back to 2D tiles when unavailable." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER3D_FAR_TERRAIN", page_id, to_translation( "3D distant terrain" ),
                 to_translation( "Display already-generated terrain up to 256 tiles and map memory up to 128 tiles in the experimental 3D renderer.  Additional loading and rendering cost applies." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER3D_TERRAIN_HEIGHT", page_id, to_translation( "3D terrain heightfield" ),
                 to_translation( "Deform outdoor ground and its attachments using the North America elevation data in the experimental 3D renderer.  Display only; gameplay and 2D rendering are unchanged." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER3D_DEBUG", page_id, to_translation( "3D visual effect debug controls" ),
                 to_translation( "Show advanced 3D visual effect toggles and allow them to change the normal presentation.  If false, every advanced effect stays enabled and its saved value is ignored." ),
                 false, options_manager::COPT_CURSES_HIDE );

        mgr.get_option( "RENDER3D_EXPERIMENTAL" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "RENDER3D_FAR_TERRAIN" ).setPrerequisite( "RENDER3D_EXPERIMENTAL" );
        mgr.get_option( "RENDER3D_TERRAIN_HEIGHT" ).setPrerequisite( "RENDER3D_EXPERIMENTAL" );
        mgr.get_option( "RENDER3D_DEBUG" ).setPrerequisite( "RENDER3D_EXPERIMENTAL" );

        const auto add_effect = [&]( const std::string & id, const translation & name,
        const translation & tooltip ) {
            mgr.add( id, page_id, name, tooltip, true, options_manager::COPT_CURSES_HIDE );
            mgr.get_option( id ).setPrerequisite( "RENDER3D_DEBUG" );
            mgr.get_option( id ).setHiddenWhenPrerequisiteUnmet();
        };

        add_effect( "RENDER3D_SKY", to_translation( "3D procedural sky" ),
                    to_translation( "Render the procedural sky background.  If false, use the simple daylight clear color." ) );
        add_effect( "RENDER3D_CLOUDS", to_translation( "3D clouds and cloud shadows" ),
                    to_translation( "Render clouds and apply their shadows and sunlight attenuation to terrain and water, independently of the sky background." ) );
        add_effect( "RENDER3D_FOG", to_translation( "3D atmospheric fog" ),
                    to_translation( "Apply distance fog to terrain and include fog in the sky and water shaders." ) );
        add_effect( "RENDER3D_LOCAL_LIGHTING", to_translation( "3D local lighting" ),
                    to_translation( "Use the continuous local light map and colored light sources for 3D terrain lighting." ) );
        add_effect( "RENDER3D_SHADOWS", to_translation( "3D sun shadows" ),
                    to_translation( "Render sun shadows with percentage-closer soft shadows.  Also required for indirect sunlight." ) );
        add_effect( "RENDER3D_GTAO", to_translation( "3D ambient occlusion (GTAO)" ),
                    to_translation( "Render ground-truth ambient occlusion using the depth prepass and a blurred occlusion texture." ) );
        add_effect( "RENDER3D_BOUNCE", to_translation( "3D indirect sunlight" ),
                    to_translation( "Diffuse sunlight indoors and around transmitting openings.  Requires daylight and working 3D sun shadows." ) );
        add_effect( "RENDER3D_WATER", to_translation( "3D advanced water" ),
                    to_translation( "Render animated waves, reflections and refraction.  If false, water remains visible as ordinary static terrain." ) );
        add_effect( "RENDER3D_PRECIPITATION", to_translation( "3D precipitation" ),
                    to_translation( "Render rain and snow particles in the 3D view.  The general Animations and Rain animation options must also be enabled." ) );
        add_effect( "RENDER3D_BLOOM", to_translation( "3D Bloom" ),
                    to_translation( "Extract and blur bright emissive surfaces for a Bloom halo.  Emissive materials themselves remain visible when this is disabled." ) );
        add_effect( "RENDER3D_COLOR_GRADING", to_translation( "3D color grading" ),
                    to_translation( "Apply exposure, saturation, contrast and shadow/highlight color grading.  Required HDR tone mapping and output conversion remain active." ) );
        add_effect( "RENDER3D_VIGNETTE", to_translation( "3D vignette" ),
                    to_translation( "Darken the edges of the final 3D image independently of other color grading." ) );
        add_effect( "RENDER3D_TILT_SHIFT", to_translation( "3D distant tilt-shift blur" ),
                    to_translation( "Softly blur distant structural terrain near the top and bottom of the view.  Creature outlines are unaffected." ) );
    } );
}

void add_graphics_overlay_and_minimap_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "color_ovl_opts",
                          to_translation( "Color overlay options" ),
                          to_translation( "Options regarding color overlay." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "NV_GREEN_TOGGLE", page_id, to_translation( "Night vision color overlay" ),
                 to_translation( "If true, toggle the color overlay from night vision goggles and other similar tools." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "COLORED_LIGHTING", page_id, to_translation( "Colored lighting" ),
                 to_translation( "Tint map tiles with the color of light sources.  If disabled, lights still illuminate the same area, but do not recolor it.  Applies to Classic, Smooth and Smooth filtered lighting." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "LIGHTING_MODE", page_id, to_translation( "Lighting" ),
        to_translation( "How the map shows light levels.  Classic: lit or shadowed tiles.  Smooth: more shades of light per tile.  Smooth filtered: shades blend across tiles.  The smooth modes need the GPU renderer.  Without it the map uses Classic." ), {
            { "classic", to_translation( "Classic" ) },
            { "smooth", to_translation( "Smooth" ) },
            { "smooth_filtered", to_translation( "Smooth filtered" ) },
        }, "smooth", options_manager::COPT_CURSES_HIDE );
        mgr.add( "MEMORY_MAP_MODE", page_id, to_translation( "Memory map overlay preset" ),
        to_translation( "Specify the overlay in which the memory map is drawn.  For the custom overlay, define RGB values for dark and bright colors as well as gamma." ), {
            { "color_pixel_darken", to_translation( "Darkened" ) },
            { "color_pixel_sepia_light", to_translation( "Sepia" ) },
            { "color_pixel_sepia_dark", to_translation( "Sepia Dark" ) },
            { "color_pixel_blue_dark", to_translation( "Blue Dark" ) },
            { "color_pixel_custom", to_translation( "Custom" ) },
        }, "color_pixel_sepia_light", options_manager::COPT_CURSES_HIDE );
        mgr.add( "LIGHTING_MEMORY_BLEND", page_id, to_translation( "Blend light into memory" ),
                 to_translation( "If true, Smooth filtered lighting fades the edge of sight into the memory map overlay, and remembered tiles next to it blend back toward what you see.  If false, the edge of sight fades into darkness." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "LIGHTING_MEMORY_BLEND" ).setPrerequisite( "LIGHTING_MODE", "smooth_filtered" );

        mgr.add( "MEMORY_RGB_DARK_RED", page_id, to_translation( "Custom dark color RGB overlay - RED" ),
                 to_translation( "Specify RGB value for color RED for dark color overlay." ),
                 0, 255, 39, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_DARK_RED" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );
        mgr.add( "MEMORY_RGB_DARK_GREEN", page_id,
                 to_translation( "Custom dark color RGB overlay - GREEN" ),
                 to_translation( "Specify RGB value for color GREEN for dark color overlay." ),
                 0, 255, 23, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_DARK_GREEN" ).setPrerequisite( "MEMORY_MAP_MODE",
                "color_pixel_custom" );
        mgr.add( "MEMORY_RGB_DARK_BLUE", page_id, to_translation( "Custom dark color RGB overlay - BLUE" ),
                 to_translation( "Specify RGB value for color BLUE for dark color overlay." ),
                 0, 255, 19, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_DARK_BLUE" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );
        mgr.add( "MEMORY_RGB_BRIGHT_RED", page_id,
                 to_translation( "Custom bright color RGB overlay - RED" ),
                 to_translation( "Specify RGB value for color RED for bright color overlay." ),
                 0, 255, 241, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_BRIGHT_RED" ).setPrerequisite( "MEMORY_MAP_MODE",
                "color_pixel_custom" );
        mgr.add( "MEMORY_RGB_BRIGHT_GREEN", page_id,
                 to_translation( "Custom bright color RGB overlay - GREEN" ),
                 to_translation( "Specify RGB value for color GREEN for bright color overlay." ),
                 0, 255, 220, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_BRIGHT_GREEN" ).setPrerequisite( "MEMORY_MAP_MODE",
                "color_pixel_custom" );
        mgr.add( "MEMORY_RGB_BRIGHT_BLUE", page_id,
                 to_translation( "Custom bright color RGB overlay - BLUE" ),
                 to_translation( "Specify RGB value for color BLUE for bright color overlay." ),
                 0, 255, 163, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_RGB_BRIGHT_BLUE" ).setPrerequisite( "MEMORY_MAP_MODE",
                "color_pixel_custom" );
        mgr.add( "MEMORY_GAMMA", page_id, to_translation( "Custom gamma for overlay" ),
                 to_translation( "Specify gamma value for overlay." ),
                 1.0f, 3.0f, 1.6f, 0.1f, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "MEMORY_GAMMA" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );
    } );
    mgr.add_empty_line( "graphics" );

    mgr.add_option_group( "graphics", options_manager::Group( "pix_minimap_opts",
                          to_translation( "Pixel minimap options" ),
                          to_translation( "Options regarding pixel minimap." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "PIXEL_MINIMAP", page_id, to_translation( "Pixel minimap" ),
                 to_translation( "If true, shows the pixel-detail minimap in game after the save is loaded.  Use the 'Toggle Pixel Minimap' action key to change its visibility during gameplay." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "PIXEL_MINIMAP_MODE", page_id, to_translation( "Pixel minimap drawing mode" ),
        to_translation( "Specified the mode in which the minimap drawn." ), {
            { "solid", to_translation( "Solid" ) },
            { "squares", to_translation( "Squares" ) },
            { "dots", to_translation( "Dots" ) }
        }, "dots", options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_MODE" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_BRIGHTNESS", page_id, to_translation( "Pixel minimap brightness" ),
                 to_translation( "Overall brightness of pixel-detail minimap." ),
                 10, 300, 100, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_BRIGHTNESS" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_HEIGHT", page_id, to_translation( "Pixel minimap height" ),
                 to_translation( "Height of pixel-detail minimap, measured in terminal rows.  Set to 0 for default spacing." ),
                 0, 100, 0, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_HEIGHT" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_SCALE_TO_FIT", page_id, to_translation( "Scale pixel minimap" ),
                 to_translation( "If true, scale pixel minimap to fit its surroundings.  May produce crappy results, especially in modes other than \"Solid\"." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_SCALE_TO_FIT" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_RATIO", page_id, to_translation( "Maintain pixel minimap aspect ratio" ),
                 to_translation( "If true, preserves the square shape of tiles shown on the pixel minimap." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_RATIO" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_BEACON_SIZE", page_id, to_translation( "Creature beacon size" ),
                 to_translation( "Controls how big the creature beacons are.  Value is in minimap tiles." ),
                 1, 4, 2, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_BEACON_SIZE" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_BLINK", page_id, to_translation( "Hostile creature beacon blink speed" ),
                 to_translation( "Controls how fast the hostile creature beacons blink on the pixel minimap.  Value is multiplied by 200ms.  0 = disabled." ),
                 0, 50, 5, options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_BLINK" ).setPrerequisite( "PIXEL_MINIMAP" );
        mgr.add( "PIXEL_MINIMAP_BG", page_id, to_translation( "Background color" ),
                 to_translation( "What color the minimap background should be.  Either based on color theme or (0,0,0) black." ),
        {
            { "theme", to_translation( "Theme" ) },
            { "black", to_translation( "Black" ) }
        }, "black", options_manager::COPT_CURSES_HIDE );
        mgr.get_option( "PIXEL_MINIMAP_BLINK" ).setPrerequisite( "PIXEL_MINIMAP" );
    } );
}

void add_graphics_display_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "graph_display_opts",
                          to_translation( "Graphical display options" ),
                          to_translation( "Options regarding graphical display." ) ),
    [&]( const std::string & page_id ) {
#if defined(TILES)
        std::vector<options_manager::id_and_option> display_list = cata_tiles::build_display_list();
        mgr.add( "DISPLAY", page_id, to_translation( "Display" ),
                 to_translation( "Sets which video display will be used to show the game.  Requires restart." ),
                 display_list, display_list.front().first, options_manager::COPT_CURSES_HIDE );
#endif
#if !defined(__ANDROID__) || !defined(__EMSCRIPTEN__)
        mgr.add( "FULLSCREEN", page_id, to_translation( "Fullscreen" ),
                 to_translation( "Starts Cataclysm in one of the fullscreen modes.  Requires restart." ),
        { { "no", to_translation( "No" ) }, { "maximized", to_translation( "Maximized" ) }, { "fullscreen", to_translation( "Fullscreen" ) }, { "windowedbl", to_translation( "Windowed borderless" ) } },
#if defined(_MSC_VER)
        "maximized", options_manager::COPT_CURSES_HIDE );
#else
        "windowedbl", options_manager::COPT_CURSES_HIDE );
#endif
#endif
#if !defined(__ANDROID__)
#   if !defined(TILES)
        mgr.add( "RENDERER", page_id, to_translation( "Renderer" ),
        to_translation( "Set which renderer to use.  Requires restart." ), { { "software", to_translation( "software" ) } },
        "software", options_manager::COPT_CURSES_HIDE );
#   else
        std::vector<options_manager::id_and_option> renderer_list = cata_tiles::build_renderer_list();
        std::string default_renderer = renderer_list.front().first;
#   if defined(_WIN32)
        for( const options_manager::id_and_option &renderer : renderer_list ) {
            if( renderer.first == "direct3d11" ) {
                default_renderer = renderer.first;
                break;
            }
        }
#   endif
        const options_manager::copt_hide_t renderer_hide = options_manager::COPT_ALWAYS_HIDE;
        mgr.add( "RENDERER", page_id, to_translation( "Renderer" ),
                 to_translation( "Set which renderer to use.  Requires restart." ), renderer_list,
                 default_renderer, renderer_hide );

        mgr.add( "GPU_BACKEND", page_id, to_translation( "GPU backend" ),
                 to_translation( "Sets which graphics API the GPU renderer uses.  Try another one if the game crashes or draws wrongly.  An SDL_GPU_DRIVER environment variable overrides this.  Requires restart." ),
                 cata_tiles::build_gpu_backend_list(), "auto", options_manager::COPT_CURSES_HIDE );
#   endif
#else
        mgr.add( "SOFTWARE_RENDERING", page_id, to_translation( "Software rendering" ),
                 to_translation( "Use software renderer instead of graphics card acceleration.  Requires restart." ),
                 android_get_default_setting( "Software rendering", false ),
                 options_manager::COPT_CURSES_HIDE );
#endif
#if defined(SDL_HINT_RENDER_BATCHING)
        mgr.add( "RENDER_BATCHING", page_id, to_translation( "Allow render batching" ),
                 to_translation( "If true, use render batching for 2D render API to make it more efficient.  Requires restart." ),
                 true, options_manager::COPT_CURSES_HIDE );
#endif
        const options_manager::copt_hide_t framebuffer_accel_hide = options_manager::COPT_ALWAYS_HIDE;
        mgr.add( "FRAMEBUFFER_ACCEL", page_id, to_translation( "Software framebuffer acceleration" ),
                 to_translation( "If true, use hardware acceleration for the framebuffer when using software rendering.  Requires restart." ),
                 false, framebuffer_accel_hide );
#if defined(__ANDROID__)
        mgr.get_option( "FRAMEBUFFER_ACCEL" ).setPrerequisite( "SOFTWARE_RENDERING" );
#endif
        const options_manager::copt_hide_t color_modulated_hide = options_manager::COPT_ALWAYS_HIDE;
        mgr.add( "USE_COLOR_MODULATED_TEXTURES", page_id,
                 to_translation( "Use color modulated textures" ),
                 to_translation( "If true, tries to use color modulated textures to speed-up ASCII drawing.  Requires restart." ),
                 false, color_modulated_hide );
        mgr.add( "SCALING_MODE", page_id, to_translation( "Scaling mode" ),
                 to_translation( "Sets the scaling mode, 'none' (default) displays at the game's native resolution, 'nearest' uses low-quality but fast scaling, and 'linear' provides high-quality scaling." ),
        {
            { "none", to_translation( "No scaling" ) },
            { "nearest", to_translation( "Nearest neighbor" ) },
            { "linear", to_translation( "Linear filtering" ) }
        }, "none", options_manager::COPT_CURSES_HIDE );
#if !defined(__ANDROID__)
        mgr.add( "SCALING_FACTOR", page_id, to_translation( "Scaling factor" ),
        to_translation( "Factor by which to scale the display.  Requires restart." ), {
            { "1", to_translation( "1x" ) },
            { "2", to_translation( "2x" ) },
            { "4", to_translation( "4x" ) }
        }, "1", options_manager::COPT_CURSES_HIDE );
#endif
    } );
}
} // namespace

void options_manager::add_options_graphics()
{
    add_graphics_anim_options( *this );
    add_empty_line( "graphics" );
    add_graphics_ascii_and_term_options( *this );
    add_empty_line( "graphics" );
    add_graphics_font_options( *this );
    add_graphics_tileset_options( *this, build_tilesets_list() );
    add_empty_line( "graphics" );
    add_graphics_render3d_options( *this );
#if defined(TILES)
    add_empty_line( "graphics" );
    render25d::register_options( *this );
#endif
    add_empty_line( "graphics" );
    add_graphics_overlay_and_minimap_options( *this );
    add_empty_line( "graphics" );
    add_graphics_display_options( *this );

    add( "FRAME_RATE_LIMIT", "performance",
         to_translation( "Frame rate limit" ),
         to_translation( "Target frame rate for smooth animations and camera panning.  "
                         "Auto matches the current display refresh rate on desktop." ),
#if defined(__ANDROID__)
    {
        { "auto", to_translation( "Auto (display refresh)" ) },
        { "30", to_translation( "30 FPS (power saver)" ) },
        { "60", to_translation( "60 FPS" ) },
        { "120", to_translation( "120 FPS" ) },
        { "unlimited", to_translation( "Unlimited" ) }
    },
    "auto",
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
