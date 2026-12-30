#include "domains/systems/options.h"

#include <string>
#include <vector>

#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"

namespace
{

void add_interface_units( options_manager &mgr, const std::string &page_id )
{
    const bool metric = SystemLocale::UseMetricSystem().value_or( true );
    mgr.add( "USE_CELSIUS", page_id, to_translation( "Temperature units" ),
    to_translation( "Switch between Fahrenheit, Celsius, and Kelvin." ), {
        { "fahrenheit", to_translation( "Fahrenheit" ) },
        { "celsius", to_translation( "Celsius" ) },
        { "kelvin", to_translation( "Kelvin" ) }
    }, "celsius" );
    mgr.add( "USE_METRIC_SPEEDS", page_id, to_translation( "Speed units" ),
    to_translation( "Switch between mph, km/h, and tiles/turn." ), {
        { "mph", to_translation( "mph" ) },
        { "km/h", to_translation( "km/h" ) },
        { "t/t", to_translation( "tiles/turn" ) }
    }, metric ? "km/h" : "mph" );
    mgr.add( "USE_METRIC_WEIGHTS", page_id, to_translation( "Mass units" ),
    to_translation( "Switch between lbs and kg." ), {
        { "lbs", to_translation( "lbs" ) },
        { "kg", to_translation( "kg" ) }
    }, metric ? "kg" : "lbs" );
    mgr.add( "VOLUME_UNITS", page_id, to_translation( "Volume units" ),
    to_translation( "Switch between the cups (c), liters (L), and quarts (qt)." ), {
        { "c", to_translation( "Cup" ) },
        { "l", to_translation( "Liter" ) },
        { "qt", to_translation( "Quart" ) }
    }, "l" );
    mgr.add( "DISTANCE_UNITS", page_id, to_translation( "Distance units" ),
    to_translation( "Switch between metric and imperial distance units." ), {
        { "metric", to_translation( "Metric" ) },
        { "imperial", to_translation( "Imperial" ) }
    }, metric ? "metric" : "imperial" );
    mgr.add( "24_HOUR", page_id, to_translation( "Time format" ),
    to_translation( "12h: AM/PM, e.g. 7:31:47 PM - 24h: Normal 24h, e.g. 21:31:47 - Military: 24h Military, e.g. 2131.47" ), {
        { "12h", to_translation( "12h" ) },
        { "24h", to_translation( "24h" ) },
        { "military", to_translation( "Military" ) }
    }, "12h" );
    mgr.add( "SHOW_MONTHS", page_id, to_translation( "Show day/month" ),
             to_translation( "Show day/month instead of season in time displays." ), true );
    mgr.add( "SHOW_VITAMIN_MASS", page_id, to_translation( "Show vitamin masses" ),
             to_translation( "Display the masses of vitamins in addition to units/RDA values in item descriptions." ),
             true );
    mgr.add( "MEASURE_PREFIX", page_id, to_translation( "Item measure prefix" ),
    to_translation( "The measure unit of item prefix.  Both - both measure unit and count, e.g. '1kg,4'.  Unit - measure unit first, e.g. '1kg'.  Count - count only, e.g. '4'." ), {
        { "both", to_translation( "Both" ) },
        { "unit", to_translation( "Unit" ) },
        { "count", to_translation( "Count" ) }
    }, "both" );
    mgr.add( "SMART_DEFAULT_DISPLAY_TYPE", page_id, to_translation( "Smart default display type" ),
             to_translation( "Auto-eval the default measure display type of item.  Liquid would display by volume.  JSON field display_type will override this option." ),
             false );
}

void add_interface_log_and_naming( options_manager &mgr )
{
    mgr.add( "LOG_ITEMS_ON_THE_GROUND", "interface", to_translation( "Items on the ground" ),
             to_translation( "Show messages about items lying on the ground when character steps on tile with them." ),
             true );
    mgr.add( "LOG_MONSTER_MOVEMENT", "interface", to_translation( "Special monster movement" ),
             to_translation( "Show messages about special monster movement: flying over the fence, diving into the water etc." ),
             true );
    mgr.add( "LOG_MONSTER_MOVE_EFFECTS", "interface",
             to_translation( "Monster attempts to free itself" ),
             to_translation( "Show messages about monster trying to free itself from effects preventing it from moving: downed, tied etc." ),
             true );
    mgr.add( "LOG_MONSTER_ATTACK_MONSTER", "interface",
             to_translation( "Monster/NPC attacking monster/NPC" ),
             to_translation( "Show messages about non-playable creatures attacking other non-playable creatures." ),
             true );
}

void add_interface_naming( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "SHOW_DRUG_VARIANTS", page_id, to_translation( "Show drug brand names" ),
             to_translation( "If true, show brand names for drugs, instead of generic functional names - 'Adderall', instead of 'prescription stimulant'." ),
             false );
    mgr.add( "SHOW_GUN_VARIANTS", page_id, to_translation( "Show gun brand names" ),
             to_translation( "If true, show brand or variant names for guns, instead of generic functional names - 'M4A1 carbine' or 'Mk 18 CQBR carbine' instead of 'M4 carbine'." ),
             false );
    mgr.add( "AMMO_IN_NAMES", page_id, to_translation( "Add ammo to weapon/magazine names" ),
             to_translation( "If true, the default ammo is added to weapon and magazine names.  For example \"Mosin-Nagant M44 (4/5)\" becomes \"Mosin-Nagant M44 (4/5 7.62x54mm)\"." ),
             true );
    mgr.add( "DETAILED_CONTAINERS", page_id, to_translation( "Detailed containers" ),
    to_translation( "All: every container has detailed remaining volume info.  - Worn: only worn containers have detailed remaining volume info.  - None: no additional info is provided." ), {
        { "ALL", to_translation( "All" ) },
        { "WORN", to_translation( "Worn" ) },
        { "NONE", to_translation( "None" ) }
    }, "WORN" );
}

void add_interface_accessibility_1( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "SDL_KEYBOARD_MODE", page_id, to_translation( "Use key code input mode" ),
             to_translation( "Use key code or symbol input on SDL.  "
                             "Symbol is recommended for non-qwerty layouts since currently "
                             "the default keybindings for key code mode only supports qwerty.  "
    "Key code is currently WIP and bypasses IMEs, caps lock, and num lock." ), {
        { "keychar", to_translation( "Symbol" ) },
        { "keycode", to_translation( "Key code" ) }
    }, "keychar", options_manager::COPT_CURSES_HIDE );
    mgr.add( "USE_PINYIN_SEARCH", page_id, to_translation( "Use pinyin in search" ),
             to_translation( "If true, pinyin (pronunciation of Chinese characters) can be used in searching/filtering "
                             "(may cause major slowdown when searching through too many entries.)" ),
             true );
    mgr.add( "FORCE_CAPITAL_YN", page_id,
             to_translation( "Force capital/modified letters in prompts" ),
             to_translation( "If true, prompts such as Y/N queries only accepts capital or modified letters, while "
                             "lower case and unmodified letters only snap the cursor to the corresponding option." ),
             true );
    mgr.add( "SNAP_TO_TARGET", page_id, to_translation( "Snap to target" ),
             to_translation( "If true, automatically follow the crosshair when firing/throwing." ),
             false );
    mgr.add( "AIM_AFTER_FIRING", page_id, to_translation( "Reaim after firing" ),
             to_translation( "If true, after firing automatically aim again if targets are available." ),
             true );
    mgr.add( "UNLOAD_RAS_WEAPON", page_id,
             to_translation( "Unload your bow etc after canceling shooting" ),
             to_translation( "If true, weapons like bow and slingshot will be unloaded when quitting aim UI." ),
             true );
    mgr.add( "QUERY_DISASSEMBLE", page_id, to_translation( "Query on item disassembly" ),
             to_translation( "If true, will query before disassembling items." ), true );
    mgr.add( "QUERY_DECONSTRUCT", page_id,
             to_translation( "Query on terrain/furniture deconstruction" ),
             to_translation( "If true, will query before deconstructing terrain/furniture." ), true );
    mgr.add( "QUERY_KEYBIND_REMOVAL", page_id, to_translation( "Query on keybinding removal" ),
             to_translation( "If true, will query before removing a keybinding from a hotkey." ),
             true );
}

void add_interface_accessibility_2( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "CLOSE_ADV_INV", page_id, to_translation( "Close advanced inventory on move all" ),
             to_translation( "If true, will close the advanced inventory when the move all items command is used." ),
             false );
    mgr.add( "OPEN_DEFAULT_ADV_INV", page_id,
             to_translation( "Open default advanced inventory layout" ),
             to_translation( "If true, open default advanced inventory layout instead of last opened layout" ),
             false );
    mgr.add( "INV_USE_ACTION_NAMES", page_id, to_translation( "Display actions in \"Use item\" menu" ),
             to_translation(
                 R"(If true, actions (like "Read", "Smoke", "Wrap tighter") will be displayed next to the corresponding items.)" ),
             true );
    mgr.add( "AUTOSELECT_SINGLE_VALID_TARGET", page_id,
             to_translation( "Autoselect if exactly one valid target" ),
             to_translation( "If true, directional actions ( like \"Examine\", \"Open\", \"Pickup\" ) will autoselect an adjacent tile if there is exactly one valid target." ),
             true );
    mgr.add( "INVENTORY_HIGHLIGHT", page_id, to_translation( "Inventory highlight mode" ),
    to_translation( "Highlight selected item's contents and parent container in inventory screen.  \"Symbol\" shows a highlighted caret and \"Highlight\" uses font highlighting." ), {
        { "symbol", to_translation( "Symbol" ) },
        { "highlight", to_translation( "Highlight" ) },
        { "disable", to_translation( "Disabled" ) }
    }, "symbol" );
    mgr.add( "HIGHLIGHT_UNREAD_RECIPES", page_id, to_translation( "Highlight unread recipes" ),
             to_translation( "If true, highlight unread recipes to allow tracking of newly learned recipes." ),
             true );
    mgr.add( "HIGHLIGHT_UNREAD_ITEMS", page_id, to_translation( "Highlight unread items" ),
             to_translation( "If true, highlight unread items to allow tracking of newly discovered items." ),
             true );
    mgr.add( "SCREEN_READER_MODE", page_id, to_translation( "Screen reader mode" ),
             to_translation( "On supported UI screens, tweaks display of text to optimize for screen readers.  Targeted towards using the open-source screen reader 'orca' using curses for display." ),
             false );
}

void add_interface_vehicle( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "VEHICLE_ARMOR_COLOR", page_id,
             to_translation( "Vehicle plating changes part color" ),
             to_translation( "If true, vehicle parts will change color if they are armor plated." ),
             true );
    mgr.add( "DRIVING_VIEW_OFFSET", page_id, to_translation( "Auto-shift the view while driving" ),
             to_translation( "If true, view will automatically shift towards the driving direction." ),
             true );
    mgr.add( "VEHICLE_DIR_INDICATOR", page_id, to_translation( "Draw vehicle facing indicator" ),
             to_translation( "If true, when controlling a vehicle, a white 'X' (in curses version) or a crosshair (in tiles version) at distance 10 from the center will display its current facing." ),
             true );
    mgr.add( "REVERSE_STEERING", page_id,
             to_translation( "Reverse steering direction in reverse" ),
             to_translation( "If true, when driving a vehicle in reverse, steering should also reverse like real life." ),
             true );
}

void add_interface_sidebar( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "SIDEBAR_POSITION", page_id, to_translation( "Sidebar position" ),
    to_translation( "Switch between sidebar on the left or on the right side.  Requires restart." ), {
        { "left", to_translation( "Left" ) },
        { "right", to_translation( "Right" ) }
    }, "right" );
    mgr.add( "SIDEBAR_SPACERS", page_id, to_translation( "Draw sidebar spacers" ),
             to_translation( "If true, adds an extra space between sidebar panels." ), false );
    mgr.add( "LOG_FLOW", page_id, to_translation( "Message log flow" ),
    to_translation( "Where new log messages should show." ), {
        { "new_top", to_translation( "Top" ) },
        { "new_bottom", to_translation( "Bottom" ) }
    }, "new_bottom" );
    mgr.add( "MESSAGE_TTL", page_id, to_translation( "Sidebar log message display duration" ),
             to_translation( "Number of turns after which a message will be removed from the sidebar log.  0 = disabled." ),
             0, 1000, 0 );
    mgr.add( "MESSAGE_COOLDOWN", page_id, to_translation( "Message cooldown" ),
             to_translation( "Number of turns during which similar messages are hidden.  0 = disabled." ),
             0, 1000, 0 );
    mgr.add( "MESSAGE_LIMIT", page_id, to_translation( "Limit message history" ),
             to_translation( "Number of messages to preserve in the history, and when saving." ),
             1, 10000, 255 );
    mgr.add( "NO_UNKNOWN_COMMAND_MSG", page_id,
             to_translation( "Suppress \"Unknown command\" messages" ),
             to_translation( "If true, pressing a key with no set function will not display a notice in the chat log." ),
             false );
    mgr.add( "ACHIEVEMENT_COMPLETED_POPUP", page_id,
             to_translation( "Popup window when achievement completed" ),
             to_translation( "Whether to trigger a popup window when completing an achievement.  "
                             "First: when completing an achievement that has not been completed in "
    "a previous game." ), {
        { "never", to_translation( "Never" ) },
        { "always", to_translation( "Always" ) },
        { "first", to_translation( "First" ) }
    }, "first" );
    mgr.add( "LOOKAROUND_POSITION", page_id, to_translation( "Look around position" ),
    to_translation( "Switch between look around panel being left or right." ), {
        { "left", to_translation( "Left" ) },
        { "right", to_translation( "Right" ) }
    }, "right" );
    mgr.add( "ACCURACY_DISPLAY", page_id, to_translation( "Aim window display style" ),
    to_translation( "How should confidence and steadiness be communicated to the player." ), {
        { "numbers", to_translation( "Numbers" ) },
        { "bars", to_translation( "Bars" ) }
    }, "bars" );
    mgr.add( "MORALE_STYLE", page_id, to_translation( "Morale style" ),
    to_translation( "Morale display style in sidebar." ), {
        { "vertical", to_translation( "Vertical" ) },
        { "horizontal", to_translation( "Horizontal" ) }
    }, "Vertical" );
    mgr.add( "AIM_WIDTH", page_id, to_translation( "Full screen Advanced Inventory Manager" ),
             to_translation( "If true, Advanced Inventory Manager menu will fit full screen, otherwise it will leave sidebar visible." ),
             false );
}

void add_interface_qol( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "MOVE_VIEW_OFFSET", page_id, to_translation( "Move view offset" ),
             to_translation( "Move view by how many squares per keypress." ), 1, 50, 1 );
    mgr.add( "FAST_SCROLL_OFFSET", page_id, to_translation( "Overmap fast scroll offset" ),
             to_translation( "With Fast Scroll option enabled, shift view on the overmap and while looking around by this many squares per keypress." ),
             1, 50, 5 );
    mgr.add( "SHOW_OVERMAP_MOD_SOURCE", page_id, to_translation( "Show mod source" ),
             to_translation( "Show which mods define items, creatures, terrain, furniture, vehicles, effects, professions and scenarios.  Includes overmap terrain at every elevation and does not require debug mode." ),
             true );
    mgr.add( "MENU_SCROLL", page_id, to_translation( "Centered menu scrolling" ),
             to_translation( "If true, menus will start scrolling in the center of the list, and keep the list centered." ),
             true );
    mgr.add( "SHIFT_LIST_ITEM_VIEW", page_id, to_translation( "Shift list item view" ),
    to_translation( "Centered or to edge, shift the view toward the selected item if it is outside of your current viewport." ), {
        { "false", to_translation( "False" ) },
        { "centered", to_translation( "Centered" ) },
        { "edge", to_translation( "To edge" ) }
    }, "centered" );
    mgr.add( "EXPLORED_ITEM_SEARCH", page_id,
             to_translation( "Explored area item search" ),
             to_translation( "If true, items seen in explored areas are remembered so they can be found via overmap search and the surroundings item list (V) even when out of sight." ),
             true );
    mgr.add( "AUTO_INV_ASSIGN", page_id, to_translation( "Auto inventory letters" ),
    to_translation( "Enabled: automatically assign letters to any carried items that lack them.  Disabled: do not auto-assign letters.  Favorites: only auto-assign letters to favorited items." ), {
        { "disabled", to_translation( "options", "Disabled" ) },
        { "enabled", to_translation( "Enabled" ) },
        { "favorites", to_translation( "Favorites" ) }
    }, "favorites" );
    mgr.add( "ITEM_HEALTH", "interface", to_translation( "Show item health" ),
             // NOLINTNEXTLINE(cata-text-style): one space after "etc."
    to_translation( "Show item health bars, descriptions like reinforced, scratched etc. or both." ), {
        { "bars", to_translation( "Bars" ) },
        { "descriptions", to_translation( "Descriptions" ) },
        { "both", to_translation( "Both" ) }
    }, "bars" );
    mgr.add( "ITEM_SYMBOLS", page_id, to_translation( "Show item symbols" ),
             to_translation( "If true, show item symbols in inventory and pick up menu." ), false );
    mgr.add( "ITEM_BODYGRAPH", page_id, to_translation( "Show armor coverage map" ),
             to_translation( "If true, show a visual representation of armor coverage in the item info window." ),
             true );
    mgr.add( "ASTERISK_POSITION", page_id, to_translation( "Favorited item's mark position" ),
    to_translation( "Where to place mark of the favorited item (asterisk): before item's name (prefix) or after item's name (suffix)." ), {
        { "prefix", to_translation( "Prefix" ) },
        { "suffix", to_translation( "Suffix" ) }
    }, "right" );
}

void add_interface_mouse_and_stats( options_manager &mgr, const std::string &page_id )
{
    mgr.add( "ENABLE_MOUSE", page_id, to_translation( "Enable mouse" ),
             to_translation( "Enable input from mouse." ), true, options_manager::COPT_NO_HIDE );
    mgr.add( "ENABLE_JOYSTICK", page_id, to_translation( "Enable joystick" ),
             to_translation( "If true, enable input from joystick." ), true,
             options_manager::COPT_CURSES_HIDE );
    mgr.add( "HIDE_CURSOR", page_id, to_translation( "Hide mouse cursor" ),
    to_translation( "Show: cursor is always shown.  Hide: cursor is hidden.  HideKB: cursor is hidden on keyboard input and unhidden on mouse movement." ), {
        { "show", to_translation( "Show" ) },
        { "hide", to_translation( "Hide" ) },
        { "hidekb", to_translation( "HideKB" ) }
    }, "show", options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "HIDE_CURSOR" ).setPrerequisite( "ENABLE_MOUSE" );
    mgr.add( "EDGE_SCROLL", page_id, to_translation( "Edge scrolling" ),
    to_translation( "Edge scrolling with the mouse." ), {
        { -1, to_translation( "options", "Disabled" ) },
        { 100, to_translation( "Slow" ) },
        { 30, to_translation( "Normal" ) },
        { 10, to_translation( "Fast" ) }
    }, -1, -1, options_manager::COPT_CURSES_HIDE );
    mgr.get_option( "EDGE_SCROLL" ).setPrerequisite( "ENABLE_MOUSE" );
}

void add_interface_trailing_groups( options_manager &mgr )
{
    mgr.add_empty_line( "interface" );
    mgr.add_option_group( "interface", options_manager::Group( "sidb_opts",
                          to_translation( "Sidebar interface options" ),
                          to_translation( "Options regarding sidebar interface." ) ),
    [&]( const std::string & page_id ) {
        add_interface_sidebar( mgr, page_id );
    } );
    mgr.add_empty_line( "interface" );
    mgr.add_option_group( "interface", options_manager::Group( "qol_opts",
                          to_translation( "QOL options" ),
                          to_translation( "Options regarding QOL." ) ),
    [&]( const std::string & page_id ) {
        add_interface_qol( mgr, page_id );
    } );
    mgr.add_empty_line( "interface" );
    mgr.add_option_group( "interface", options_manager::Group( "mouse_cont_opts",
                          to_translation( "Mouse control options" ),
                          to_translation( "Options regarding mouse control." ) ),
    [&]( const std::string & page_id ) {
        add_interface_mouse_and_stats( mgr, page_id );
    } );
    mgr.add_empty_line( "interface" );
    mgr.add_option_group( "interface", options_manager::Group( "inventory_stats_opts",
                          to_translation( "Inventory stats options" ),
                          to_translation( "Options regarding the status summary shown in the header of many inventory screens." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "SHOW_MAX_SPACE", page_id, to_translation( "Show max-sized spaces" ),
                 to_translation( "Display the max-sized pocket space when different from the current free space." ),
                 true );
        mgr.add( "SHOW_OTHER_SPACES", page_id, to_translation( "Show 'other' spaces" ),
                 to_translation( "Display up to this many entries in the list of 'other' (not largest/longest) spaces.  0 will disable the list completely." ),
                 0, 5, 0 );
    } );
}

} // namespace

void options_manager::add_options_interface()
{
    add_empty_line( "interface" );
    add( "USE_LANG", "interface", to_translation( "Language" ),
         to_translation( "Switch language.  Each percentage is the fraction of strings translated for that language." ),
         options_manager::get_lang_options(), "" );
    add_empty_line( "interface" );
    add_option_group( "interface", Group( "measurement_unit", to_translation( "Measurement units" ),
                                          to_translation( "Options regarding measurement units." ) ),
    [this]( const std::string & page_id ) {
        add_interface_units( *this, page_id );
    } );
    add_empty_line( "interface" );
    add_option_group( "interface", Group( "additional_messages_in_log",
                                          to_translation( "Additional messages in the log" ),
                                          to_translation( "If true, some additional messages will be shown in the sidebar message log." ) ),
    [this]( const std::string & ) {
        add_interface_log_and_naming( *this );
    } );
    add_empty_line( "interface" );
    add_option_group( "interface", Group( "naming_opts", to_translation( "Naming options" ),
                                          to_translation( "Options regarding the naming of items." ) ),
    [this]( const std::string & page_id ) {
        add_interface_naming( *this, page_id );
    } );
    add_empty_line( "interface" );
    add_option_group( "interface", Group( "accessibility", to_translation( "Accessibility options" ),
                                          to_translation( "Options regarding the accessibility." ) ),
    [this]( const std::string & page_id ) {
        add_interface_accessibility_1( *this, page_id );
        add_interface_accessibility_2( *this, page_id );
    } );
    add_empty_line( "interface" );
    add( "DIAG_MOVE_WITH_MODIFIERS_MODE", "interface",
         to_translation( "Diagonal movement with cursor keys and modifiers" ),
    to_translation( "Allows diagonal movement with cursor keys using CTRL and SHIFT modifiers.  Diagonal movement action keys are taken from keybindings, so you need these to be configured." ), {
        { "none", to_translation( "None" ) },
        { "mode1", to_translation( "Mode 1: Numpad Emulation" ) },
        { "mode2", to_translation( "Mode 2: CW/CCW" ) },
        { "mode3", to_translation( "Mode 3: L/R Tilt" ) },
        { "mode4", to_translation( "Mode 4: Diagonal Lock" ) }
    }, "none", COPT_CURSES_HIDE );
    add_empty_line( "interface" );
    add_option_group( "interface", Group( "veh_intf_opts",
                                          to_translation( "Vehicle interface options" ),
                                          to_translation( "Options regarding vehicle interface." ) ),
    [this]( const std::string & page_id ) {
        add_interface_vehicle( *this, page_id );
    } );
    add_interface_trailing_groups( *this );
}
