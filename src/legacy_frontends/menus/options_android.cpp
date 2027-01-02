#include "domains/systems/options.h"

#include <string>

#include "core/android_ui_mode.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/options_helpers.h"

#if defined(__ANDROID__)
namespace
{
void add_android_display_and_keyboard_options( options_manager &mgr )
{
    mgr.add( "ANDROID_QUICKSAVE", "android", to_translation( "Quicksave on app lose focus" ),
             to_translation( "If true, quicksave whenever the app loses focus (screen locked, app moved into background etc.)  WARNING: Experimental.  This may result in corrupt save games." ),
             false );
    mgr.add( "ANDROID_STORAGE_LOCATION", "android",
             to_translation( "User data storage location" ),
             to_translation( "Choose where user data (saves, config, mods, soundpacks) is stored.  App storage uses Android/data without extra permissions.  Public Documents uses Documents/cataclysm-ccb, requests storage permission on next launch, and copies missing data from app storage on first migration without overwriting existing Documents files.  Requires restart." ),
    {
        { "app_data", to_translation( "App storage" ) },
        { "documents", to_translation( "Public Documents" ) }
    }, android_get_default_string_setting( "Android storage location", "app_data" ) );
    mgr.add_empty_line( "android" );

    mgr.add_option_group( "android", options_manager::Group( "android_display_opts",
                          to_translation( "Android display options" ),
                          to_translation( "Options regarding Android system bars and display insets." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_SYSTEM_UI_MODE", page_id, to_translation( "Android system bars" ),
                 to_translation( "Controls whether Android status and navigation bars are visible and whether the game may draw behind them.  This does not control Back button handling." ),
        {
            { "system_bars", to_translation( "Show system bars" ) },
            { "fullscreen", to_translation( "Fullscreen" ) },
            { "edge_to_edge", to_translation( "Edge-to-edge fullscreen" ) }
        }, android_get_default_string_setting( "Android system UI mode", "system_bars" ) );
        mgr.add( "ANDROID_RENDER_SAFE_AREA", page_id, to_translation( "Confine display to safe area" ),
                 to_translation( "If true, keep the game within the screen's safe area so it does not draw under the camera cutout or other unsafe edges.  If false, the game fills the entire screen.  This does not show or hide Android system bars." ),
                 true );
    } );
    mgr.add_empty_line( "android" );

    mgr.add_option_group( "android", options_manager::Group( "android_keyboard_opts",
                          to_translation( "Android keyboard options" ),
                          to_translation( "Options regarding Android keyboard." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_TRAP_BACK_BUTTON", page_id, to_translation( "Trap Back button" ),
                 to_translation( "If true, the back button will NOT back out of the app and will be passed to the application as SDL_SCANCODE_AC_BACK.  Requires restart." ),
                 android_get_default_setting( "Trap Back button", true ) );
        mgr.add( "ANDROID_NATIVE_UI", page_id, to_translation( "Use native Android UI menus" ),
                 to_translation( "If true, native Android dialogs are used for some in-game menus, such as popup messages and yes/no dialogs." ),
                 android_get_default_setting( "Native Android UI", true ) );
        mgr.add( "ANDROID_AUTO_KEYBOARD", page_id, to_translation( "Auto-manage virtual keyboard" ),
                 to_translation( "If true, automatically show/hide the virtual keyboard when necessary based on context.  If false, virtual keyboard must be toggled manually." ),
                 true );
        mgr.add( "ANDROID_KEYBOARD_SCREEN_SCALE", page_id,
                 to_translation( "Virtual keyboard screen scale" ),
                 to_translation( "If true, when the virtual keyboard is visible, scale the screen to prevent overlapping.  Useful for text entry so you can see what you're typing." ),
                 true );
    } );
}

void add_android_joystick_options( options_manager &mgr )
{
    mgr.add( "ANDROID_VIBRATION", "android", to_translation( "Vibration duration" ),
             to_translation( "If non-zero, vibrate the device for this long on input, in milliseconds.  Ignored if hardware keyboard connected." ),
             0, 200, 0 );
    mgr.add_empty_line( "android" );

    mgr.add_option_group( "android", options_manager::Group( "joystick_android_opts",
                          to_translation( "Android joystick options" ),
                          to_translation( "Options regarding Android joystick." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_SHOW_VIRTUAL_JOYSTICK", page_id, to_translation( "Show virtual joystick" ),
                 to_translation( "If true, show the virtual joystick when touching and holding the screen.  Gives a visual indicator of deadzone and stick deflection." ),
                 true );
        mgr.add( "ANDROID_VIRTUAL_JOYSTICK_OPACITY", page_id,
                 to_translation( "Virtual joystick opacity" ),
                 to_translation( "The opacity of the on-screen virtual joystick, as a percentage." ), 0, 100, 20 );
        mgr.add( "ANDROID_DEADZONE_RANGE", page_id, to_translation( "Virtual joystick deadzone size" ),
                 to_translation( "While using the virtual joystick, deflecting the stick beyond this distance will trigger directional input.  Specified as a percentage of longest screen edge." ),
                 0.01f, 0.2f, 0.03f, 0.001f, options_manager::COPT_NO_HIDE, "%.3f" );
        mgr.add( "ANDROID_REPEAT_DELAY_RANGE", page_id, to_translation( "Virtual joystick size" ),
                 to_translation( "While using the virtual joystick, deflecting the stick by this much will repeat input at the deflected rate (see below).  Specified as a percentage of longest screen edge." ),
                 0.05f, 0.5f, 0.10f, 0.001f, options_manager::COPT_NO_HIDE, "%.3f" );
        mgr.add( "ANDROID_VIRTUAL_JOYSTICK_FOLLOW", page_id,
                 to_translation( "Virtual joystick follows finger" ),
                 to_translation( "If true, the virtual joystick will follow when sliding beyond its range." ),
                 false );
        mgr.add( "ANDROID_REPEAT_DELAY_MAX", page_id,
                 to_translation( "Virtual joystick repeat rate (centered)" ),
                 to_translation( "When the virtual joystick is centered, how fast should input events repeat, in milliseconds." ),
                 50, 1000, 50 );
        mgr.add( "ANDROID_REPEAT_DELAY_MIN", page_id,
                 to_translation( "Virtual joystick repeat rate (deflected)" ),
                 to_translation( "When the virtual joystick is fully deflected, how fast should input events repeat, in milliseconds." ),
                 50, 1000, 50 );
        mgr.add( "ANDROID_SENSITIVITY_POWER", page_id,
                 to_translation( "Virtual joystick repeat rate sensitivity" ),
                 to_translation( "As the virtual joystick moves from centered to fully deflected, this value is an exponent that controls the blend between the two repeat rates defined above.  1.0 = linear." ),
                 0.1f, 5.0f, 0.10f, 0.05f, options_manager::COPT_NO_HIDE, "%.2f" );
        mgr.add( "ANDROID_INITIAL_DELAY", page_id, to_translation( "Input repeat delay" ),
                 to_translation( "While touching the screen, wait this long before showing the virtual joystick and repeating input, in milliseconds.  Also used to determine tap/double-tap detection, flick detection and toggling quick shortcuts." ),
                 150, 1000, 250 );
        mgr.add( "ANDROID_HIDE_HOLDS", page_id, to_translation( "Virtual joystick hides shortcuts" ),
                 to_translation( "If true, hides on-screen keyboard shortcuts while using the virtual joystick.  Helps keep the view uncluttered while traveling long distances and navigating menus." ),
                 true );
    } );
}

void add_android_gesture_and_shortcut_options( options_manager &mgr )
{
    mgr.add_option_group( "android", options_manager::Group( "shortcut_android_opts",
                          to_translation( "Android shortcut options" ),
                          to_translation( "Options regarding Android shortcut." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_SHORTCUT_DEFAULTS", page_id, to_translation( "Default gameplay shortcuts" ),
                 to_translation( "The default set of gameplay shortcuts to show.  Used on starting a new game and whenever all gameplay shortcuts are removed." ),
                 "0mi", 30 );
        mgr.add( "ANDROID_ACTIONMENU_AUTOADD", page_id,
                 to_translation( "Add shortcuts for action menu selections" ),
                 to_translation( "If true, automatically add a shortcut for actions selected via the in-game action menu." ),
                 true );
        mgr.add( "ANDROID_INVENTORY_AUTOADD", page_id,
                 to_translation( "Add shortcuts for inventory selections" ),
                 to_translation( "If true, automatically add a shortcut for items selected via the inventory." ),
                 true );
    } );
    mgr.add_empty_line( "android" );

    mgr.add_option_group( "android", options_manager::Group( "gestures_android_opts",
                          to_translation( "Android gestures options" ),
                          to_translation( "Options regarding Android gestures." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_IMGUI_TOUCH", page_id,
                 to_translation( "Direct touch and swipe scrolling in UI panels" ),
                 to_translation( "If true, tapping and vertical dragging inside supported UI lists and panels (such as crafting) directly selects items and scrolls the panel.  If false, screen touches continue to use the virtual joystick and legacy gestures." ),
                 false );
        if( android_ui_mode::is_new_ui_build() ) {
            mgr.add( "ANDROID_LONG_PRESS_CONTEXT", page_id,
                     to_translation( "Long press selects a map tile" ),
                     to_translation( "If true, holding one finger still during gameplay opens precise tile selection instead of repeatedly sending the tap key." ),
                     true );
            mgr.add( "ANDROID_CONTEXT_ZOOM", page_id, to_translation( "Tile selection zoom" ),
                     to_translation( "Temporarily enlarge map tiles to at least this scale while selecting a tile after a long press." ),
                     4, 64, 48 );
            mgr.add( "ANDROID_CONTINUOUS_ZOOM", page_id, to_translation( "Continuous pinch zoom" ),
                     to_translation( "If true, pinch gestures resize map tiles continuously instead of changing one large zoom step after release." ),
                     true );
            mgr.add( "ANDROID_ZOOM_MIN", page_id, to_translation( "Minimum map zoom" ),
                     to_translation( "The smallest map tile scale allowed during continuous Android pinch zoom." ),
                     4, 64, 4 );
            mgr.add( "ANDROID_ZOOM_MAX", page_id, to_translation( "Maximum map zoom" ),
                     to_translation( "The largest map tile scale allowed during continuous Android pinch zoom." ),
                     4, 64, 64 );
        }
        mgr.add( "ANDROID_TAP_KEY", page_id, to_translation( "Tap key (in-game)" ),
                 to_translation( "The key to press when tapping during gameplay." ), ".", 3 );
        mgr.add( "ANDROID_2_TAP_KEY", page_id, to_translation( "Two-finger tap key (in-game)" ),
                 to_translation( "The key to press when tapping with two fingers during gameplay." ), "i", 3 );
        mgr.add( "ANDROID_2_SWIPE_UP_KEY", page_id, to_translation( "Two-finger swipe up key (in-game)" ),
                 to_translation( "The key to press when swiping up with two fingers during gameplay." ), "K", 3 );
        mgr.add( "ANDROID_2_SWIPE_DOWN_KEY", page_id,
                 to_translation( "Two-finger swipe down key (in-game)" ),
                 to_translation( "The key to press when swiping down with two fingers during gameplay." ), "J", 3 );
        mgr.add( "ANDROID_2_SWIPE_LEFT_KEY", page_id,
                 to_translation( "Two-finger swipe left key (in-game)" ),
                 to_translation( "The key to press when swiping left with two fingers during gameplay." ), "L", 3 );
        mgr.add( "ANDROID_2_SWIPE_RIGHT_KEY", page_id,
                 to_translation( "Two-finger swipe right key (in-game)" ),
                 to_translation( "The key to press when swiping right with two fingers during gameplay." ), "H", 3 );
        mgr.add( "ANDROID_PINCH_IN_KEY", page_id, to_translation( "Pinch in key (in-game)" ),
                 to_translation( "The key to press when pinching in during gameplay." ), "Z", 3 );
        mgr.add( "ANDROID_PINCH_OUT_KEY", page_id, to_translation( "Pinch out key (in-game)" ),
                 to_translation( "The key to press when pinching out during gameplay." ), "z", 3 );
    } );
}

void add_android_ingame_and_screen_shortcut_options( options_manager &mgr )
{
    mgr.add_option_group( "android", options_manager::Group( "shortcut_android_in_game_opts",
                          to_translation( "Android shortcut options" ),
                          to_translation( "Options regarding in-game shortcut." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_SHORTCUT_AUTOADD", page_id,
                 to_translation( "Auto-manage contextual gameplay shortcuts" ),
                 to_translation( "If true, contextual in-game shortcuts are added and removed automatically as needed: examine, close, butcher, move up/down, control vehicle, pickup, toggle enemy + safe mode, sleep." ),
                 true );
        mgr.add( "ANDROID_SHORTCUT_AUTOADD_FRONT", page_id,
                 to_translation( "Move contextual gameplay shortcuts to front" ),
                 to_translation( "If the option above is enabled, specifies whether contextual in-game shortcuts will be added to the front or back of the shortcuts list.  If true, makes them easier to reach.  If false, reduces shuffling of shortcut positions." ),
                 false );
        mgr.add( "ANDROID_SHORTCUT_MOVE_FRONT", page_id, to_translation( "Move used shortcuts to front" ),
                 to_translation( "If true, using an existing shortcut will always move it to the front of the shortcuts list.  If false, only shortcuts typed via keyboard will move to the front." ),
                 false );
        mgr.add( "ANDROID_SHORTCUT_ZONE", page_id,
                 to_translation( "Separate shortcuts for No Auto Pickup zones" ),
                 to_translation( "If true, separate gameplay shortcuts will be used within No Auto Pickup zones.  Useful for keeping home base actions separate from exploring actions." ),
                 true );
        mgr.add( "ANDROID_SHORTCUT_REMOVE_TURNS", page_id,
                 to_translation( "Turns to remove unused gameplay shortcuts" ),
                 to_translation( "If non-zero, unused gameplay shortcuts will be removed after this many turns (as in discrete player actions, not world calendar turns)." ),
                 0, 1000, 0 );
        mgr.add( "ANDROID_SHORTCUT_PERSISTENCE", page_id, to_translation( "Shortcuts persistence" ),
                 to_translation( "If true, shortcuts are saved/restored with each save game.  If false, shortcuts reset between sessions." ),
                 true );
    } );
    mgr.add_empty_line( "android" );

    mgr.add_option_group( "android", options_manager::Group( "shortc_screen_opts",
                          to_translation( "Shortcut screen options" ),
                          to_translation( "Options regarding shortcut screen." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "ANDROID_SHORTCUT_POSITION", page_id, to_translation( "Shortcuts position" ),
                 to_translation( "Switch between shortcuts on the left or on the right side of the screen." ),
        { { "left", to_translation( "Left" ) }, { "right", to_translation( "Right" ) } }, "left" );
        mgr.add( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE", page_id,
                 to_translation( "Shortcuts screen percentage" ),
                 to_translation( "How much of the screen can shortcuts occupy, as a percentage of total screen width." ),
                 10, 100, 100 );
        mgr.add( "ANDROID_SHORTCUT_OVERLAP", page_id, to_translation( "Shortcuts overlap screen" ),
                 to_translation( "If true, shortcuts will be drawn transparently overlapping the game screen.  If false, the game screen size will be reduced to fit the shortcuts below." ),
                 true );
        mgr.add( "ANDROID_SHORTCUT_OPACITY_BG", page_id, to_translation( "Shortcut opacity (background)" ),
                 to_translation( "The background opacity of on-screen keyboard shortcuts, as a percentage." ),
                 0, 100, 75 );
        mgr.add( "ANDROID_SHORTCUT_OPACITY_SHADOW", page_id,
                 to_translation( "Shortcut opacity (shadow)" ),
                 to_translation( "The shadow opacity of on-screen keyboard shortcuts, as a percentage." ),
                 0, 100, 100 );
        mgr.add( "ANDROID_SHORTCUT_OPACITY_FG", page_id, to_translation( "Shortcut opacity (text)" ),
                 to_translation( "The foreground opacity of on-screen keyboard shortcuts, as a percentage." ),
                 0, 100, 100 );
        mgr.add( "ANDROID_SHORTCUT_COLOR", page_id, to_translation( "Shortcut color" ),
                 to_translation( "The color of on-screen keyboard shortcuts." ), 0, 15, 15 );
        mgr.add( "ANDROID_SHORTCUT_BORDER", page_id, to_translation( "Shortcut border" ),
                 to_translation( "The border of each on-screen keyboard shortcut in pixels." ), 0, 16, 0 );
        mgr.add( "ANDROID_SHORTCUT_WIDTH_MIN", page_id, to_translation( "Shortcut width (min)" ),
                 to_translation( "The minimum width of each on-screen keyboard shortcut in pixels.  Only relevant when lots of shortcuts are visible at once." ),
                 20, 1000, 50 );
        mgr.add( "ANDROID_SHORTCUT_WIDTH_MAX", page_id, to_translation( "Shortcut width (max)" ),
                 to_translation( "The maximum width of each on-screen keyboard shortcut in pixels." ),
                 50, 1000, 160 );
        mgr.add( "ANDROID_SHORTCUT_HEIGHT", page_id, to_translation( "Shortcut height" ),
                 to_translation( "The height of each on-screen keyboard shortcut in pixels." ),
                 50, 1000, 130 );
    } );
}
} // namespace
#endif

void options_manager::add_options_android()
{
#if defined(__ANDROID__)
    add_android_display_and_keyboard_options( *this );
    add_empty_line( "android" );
    add_android_joystick_options( *this );
    add_empty_line( "android" );
    add_android_gesture_and_shortcut_options( *this );
    add_empty_line( "android" );
    add_android_ingame_and_screen_shortcut_options( *this );
#endif
}
