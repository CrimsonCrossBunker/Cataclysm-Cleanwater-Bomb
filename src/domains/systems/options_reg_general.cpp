#include "domains/systems/options.h"

#include <algorithm>
#include <string>
#include <vector>

#include "domains/systems/game_constants.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/translations.h"

namespace
{

void add_general_auto_pickup( options_manager &mgr )
{
    mgr.add( "AUTO_PICKUP", "general", to_translation( "Auto pickup enabled" ),
             to_translation( "If true, enable item auto pickup.  Change pickup rules with the Auto pickup manager." ),
             false );
    mgr.add( "AUTO_INSERT_POCKETS_DISABLED", "general",
             to_translation( "Disable automatic pocket insertion by default" ),
             to_translation( "If true, pockets without an explicit automatic insertion setting will not accept items automatically.  Enable individual pockets in pocket settings.  Manually inserting items is still allowed." ),
             false );
    mgr.add( "AUTO_PICKUP_ADJACENT", "general", to_translation( "Auto pickup adjacent" ),
             to_translation( "If true, enable auto pickup items one tile around to the player.  You can assign No Auto Pickup zones with the Zones manager for e.g. your homebase." ),
             false );
    mgr.get_option( "AUTO_PICKUP_ADJACENT" ).setPrerequisite( "AUTO_PICKUP" );
    mgr.add( "AUTO_PICKUP_OWNED", "general", to_translation( "Auto pickup owned items" ),
             to_translation( "If true, items that belong to your faction will be included in auto pickup." ),
             false );
    mgr.get_option( "AUTO_PICKUP_OWNED" ).setPrerequisite( "AUTO_PICKUP" );
    mgr.add( "AUTO_PICKUP_WEIGHT_LIMIT", "general", to_translation( "Auto pickup weight limit" ),
             to_translation( "Auto pickup items with weight less than or equal to [option] * 50 grams.  You must also set the small items option.  0 = disabled." ),
             0, 100, 0 );
    mgr.get_option( "AUTO_PICKUP_WEIGHT_LIMIT" ).setPrerequisite( "AUTO_PICKUP" );
    mgr.add( "AUTO_PICKUP_VOLUME_LIMIT", "general", to_translation( "Auto pickup volume limit" ),
             to_translation( "Auto pickup items with volume less than or equal to [option] * 50 milliliters.  You must also set the light items option.  0 = disabled." ),
             0, 100, 0 );
    mgr.get_option( "AUTO_PICKUP_VOLUME_LIMIT" ).setPrerequisite( "AUTO_PICKUP" );
    mgr.add( "AUTO_PICKUP_SAFEMODE", "general", to_translation( "Auto pickup safe mode" ),
             to_translation( "If true, auto pickup is disabled as long as you can see monsters nearby.  This is affected by 'Safe mode proximity distance'." ),
             false );
    mgr.get_option( "AUTO_PICKUP_SAFEMODE" ).setPrerequisite( "AUTO_PICKUP" );
    mgr.add( "NO_AUTO_PICKUP_ZONES_LIST_ITEMS", "general",
             to_translation( "List items within no auto pickup zones" ),
             to_translation( "If true, you will see messages about items you step on, within no auto pickup zones." ),
             true );
    mgr.get_option( "NO_AUTO_PICKUP_ZONES_LIST_ITEMS" ).setPrerequisite( "AUTO_PICKUP" );
}

void add_general_auto_features( options_manager &mgr )
{
    mgr.add( "AUTO_FEATURES", "general", to_translation( "Additional auto features" ),
             to_translation( "If true, enables configured auto features below.  Disabled as long as any enemy monster is seen." ),
             false );
    mgr.add( "AUTO_PULP_BUTCHER", "general", to_translation( "Auto pulp or butcher" ),
             to_translation( "Action to perform when 'Auto pulp or butcher' is enabled.  Pulp: Pulp corpses you stand on.  - Pulp Adjacent: Also pulp corpses adjacent from you.  - Butcher: Butcher corpses you stand on." ), {
        { "off", to_translation( "options", "Disabled" ) },
        { "pulp", to_translation( "Pulp" ) },
        { "pulp_zombie_only", to_translation( "Pulp Zombies Only" ) },
        { "pulp_adjacent", to_translation( "Pulp Adjacent" ) },
        { "pulp_adjacent_zombie_only", to_translation( "Pulp Adjacent Zombie Only" ) },
        { "pulp_or_dismember", to_translation( "Pulp or Dismember" ) },
        { "pulp_or_dismember_adjacent", to_translation( "Pulp or Dismember Adjacent" ) },
        { "pulp_or_dismember_zombies_only", to_translation( "Pulp or Dismember Zombie Only" ) },
        { "pulp_or_dismember_zombies_only_adjacent", to_translation( "Pulp or Dismember Adjacent Zombie Only" ) },
        { "butcher", to_translation( "Butcher" ) }
    }, "off" );
    mgr.get_option( "AUTO_PULP_BUTCHER" ).setPrerequisite( "AUTO_FEATURES" );
    mgr.add( "AUTO_MINING", "general", to_translation( "Auto mining" ),
             to_translation( "If true, enables automatic use of wielded pickaxes and jackhammers whenever trying to move into mineable terrain." ),
             false );
    mgr.get_option( "AUTO_MINING" ).setPrerequisite( "AUTO_FEATURES" );
    mgr.add( "AUTO_MOPPING", "general", to_translation( "Auto mopping" ),
             to_translation( "If true, enables automatic use of wielded mops to clean surrounding terrain." ),
             false );
    mgr.get_option( "AUTO_MOPPING" ).setPrerequisite( "AUTO_FEATURES" );
    mgr.add( "AUTO_FORAGING", "general", to_translation( "Auto foraging" ),
             to_translation( "Action to perform when 'Auto foraging' is enabled.  Bushes: Only forage bushes.  - Trees: Only forage trees.  - Crops: Only forage crops.  - Everything: Forage bushes, trees, crops, and everything else including flowers, cattails etc." ), {
        { "off", to_translation( "options", "Disabled" ) },
        { "bushes", to_translation( "Bushes" ) },
        { "trees", to_translation( "Trees" ) },
        { "crops", to_translation( "Crops" ) },
        { "all", to_translation( "Everything" ) }
    }, "off" );
    mgr.get_option( "AUTO_FORAGING" ).setPrerequisite( "AUTO_FEATURES" );
}

void add_general_safety( options_manager &mgr )
{
    mgr.add( "ACID_DANGER_WARNING", "general", to_translation( "Acid hazard warnings" ),
             to_translation( "Warn before entering acid and prevent pulping acid-filled corpses without adequate protection.  Disabling this permits these actions and suppresses acid activity interruptions, but does not prevent acid damage or corrosion." ),
             true );
    mgr.add( "DANGEROUS_TERRAIN_WARNING_PROMPT", "general",
             to_translation( "Dangerous terrain warning prompt" ),
             to_translation( "Always: You will be prompted to move onto dangerous tiles.  Running: You will only be able to move onto dangerous tiles while running and will be prompted.  Crouching: You will only be able to move onto a dangerous tile while crouching and will be prompted.  Never:  You will not be able to move onto a dangerous tile unless running and will not be warned or prompted." ), {
        { "ALWAYS", to_translation( "Always" ) },
        { "RUNNING", to_translation( "Running" ) },
        { "CROUCHING", to_translation( "Crouching" ) },
        { "NEVER", to_translation( "Never" ) }
    }, "ALWAYS" );
    mgr.add( "FORCE_SMART_CONTROLLER_OFF_ON_ENGINE_STOP", "general",
             to_translation( "Force smart engine controller off" ),
             to_translation( "If enabled, turn off the smart engine controller when you turn off the engine of the car without an electric motor." ), {
        { "disabled", to_translation( "options", "Disabled" ) },
        { "enabled", to_translation( "Enabled" ) },
        { "ask", to_translation( "Ask" ) }
    }, "ask" );
}

void add_general_safemode( options_manager &mgr )
{
    mgr.add( "SAFEMODEDEFAULTSTATE", "general", to_translation( "Safe mode default state" ),
             to_translation( "The default state of safe mode when starting game." ), true );
    mgr.add( "SAFEMODEPROXIMITY", "general", to_translation( "Safe mode proximity distance" ),
             to_translation( "If safe mode is enabled, distance to hostiles at which safe mode should show a warning.  0 = Max player view distance.  This option only has effect when no safe mode rule is specified.  Otherwise, edit the default rule in Safe mode manager instead of this value." ),
             0, MAX_VIEW_DISTANCE, 0 );
    mgr.add( "SAFEMODEVEH", "general", to_translation( "Safe mode when driving" ),
             to_translation( "If true, safe mode will alert you of hostiles while you are driving a vehicle." ),
             false );
    mgr.add( "AUTOSAFEMODE", "general", to_translation( "Auto reactivate safe mode" ),
             to_translation( "If true, safe mode will automatically reactivate after a certain number of turns.  See option 'Turns to auto reactivate safe mode.'" ),
             false );
    mgr.add( "AUTOSAFEMODETURNS", "general", to_translation( "Turns to auto reactivate safe mode" ),
             to_translation( "Number of turns after which safe mode is reactivated.  Will only reactivate if no hostiles are in 'Safe mode proximity distance.'" ),
             1, 600, 50 );
    mgr.add( "SAFEMODEIGNORETURNS", "general", to_translation( "Turns to remember ignored monsters" ),
             to_translation( "Number of turns an ignored monster stays ignored after it is no longer seen.  0 disables this option and monsters are permanently ignored." ),
             0, 3600, 200 );
}

void add_general_autosave_and_notes( options_manager &mgr )
{
    mgr.add( "AUTOSAVE", "general", to_translation( "Autosave" ),
             to_translation( "If true, game will periodically save the map.  Autosaves occur based on in-game turns or realtime minutes, whichever is larger." ),
             true );
    mgr.add( "AUTOSAVE_TURNS", "general", to_translation( "Game turns between autosaves" ),
             to_translation( "Number of game turns between autosaves." ), 10, 1000, 50 );
    mgr.get_option( "AUTOSAVE_TURNS" ).setPrerequisite( "AUTOSAVE" );
    mgr.add( "AUTOSAVE_MINUTES", "general", to_translation( "Real minutes between autosaves" ),
             to_translation( "Number of realtime minutes between autosaves." ), 0, 127, 5 );
    mgr.get_option( "AUTOSAVE_MINUTES" ).setPrerequisite( "AUTOSAVE" );
}

void add_general_notes( options_manager &mgr )
{
    mgr.add( "AUTO_NOTES", "general", to_translation( "Auto notes" ),
             to_translation( "If true, automatically sets notes." ), false );
    mgr.add( "AUTO_NOTES_STAIRS", "general", to_translation( "Auto notes (stairs)" ),
             to_translation( "If true, automatically sets notes on places that have stairs that go up or down." ),
             false );
    mgr.get_option( "AUTO_NOTES_STAIRS" ).setPrerequisite( "AUTO_NOTES" );
    mgr.add( "AUTO_NOTES_MAP_EXTRAS", "general", to_translation( "Auto notes (map extras)" ),
             to_translation( "If true, automatically sets notes on places that contain various map extras." ),
             false );
    mgr.get_option( "AUTO_NOTES_MAP_EXTRAS" ).setPrerequisite( "AUTO_NOTES" );
    mgr.add( "AUTO_NOTES_DROPPED_FAVORITES", "general",
             to_translation( "Auto notes (dropped favorites)" ),
             to_translation( "If true, automatically sets notes when player drops favorited items." ),
             false );
    mgr.get_option( "AUTO_NOTES_DROPPED_FAVORITES" ).setPrerequisite( "AUTO_NOTES" );
}

void add_general_sound( options_manager &mgr,
                        const std::vector<options_manager::id_and_option> &soundpacks )
{
    mgr.add( "SOUND_ENABLED", "general", to_translation( "Sound enabled" ),
             to_translation( "If true, music and sound are enabled." ), true,
             options_manager::COPT_NO_SOUND_HIDE );
    mgr.add( "SOUNDPACKS", "general", to_translation( "Choose soundpack" ),
             to_translation( "Choose the soundpack you want to use.  Requires restart." ),
             soundpacks, std::any_of( soundpacks.begin(), soundpacks.end(),
    []( const options_manager::id_and_option & option ) {
        return option.first == "CC-Sounds";
    } ) ? "CC-Sounds" : "basic", options_manager::COPT_NO_SOUND_HIDE );
    mgr.get_option( "SOUNDPACKS" ).setPrerequisite( "SOUND_ENABLED" );
    mgr.add( "MUSIC_VOLUME", "general", to_translation( "Music volume" ),
             to_translation( "Adjust the volume of the music being played in the background." ),
             0, 128, 100, options_manager::COPT_NO_SOUND_HIDE );
    mgr.get_option( "MUSIC_VOLUME" ).setPrerequisite( "SOUND_ENABLED" );
    mgr.add( "SOUND_EFFECT_VOLUME", "general", to_translation( "Sound effect volume" ),
             to_translation( "Adjust the volume of sound effects being played by the game." ),
             0, 128, 100, options_manager::COPT_NO_SOUND_HIDE );
    mgr.get_option( "SOUND_EFFECT_VOLUME" ).setPrerequisite( "SOUND_ENABLED" );
    mgr.add( "AMBIENT_SOUND_VOLUME", "general", to_translation( "Ambient sound volume" ),
             to_translation( "Adjust the volume of ambient sounds being played by the game." ),
             0, 128, 100, options_manager::COPT_NO_SOUND_HIDE );
    mgr.get_option( "AMBIENT_SOUND_VOLUME" ).setPrerequisite( "SOUND_ENABLED" );
}

void add_general_misc( options_manager &mgr )
{
    mgr.add( "CIRCLEDIST", "general", to_translation( "Circular distances" ),
             to_translation( "If true, the game will calculate range in a realistic way: light sources will be circles, diagonal movement will cover more ground and take longer.  If false, everything is square: moving to the northwest corner of a building takes as long as moving to the north wall." ),
             true );
    mgr.add( "DROP_EMPTY", "general", to_translation( "Drop empty containers" ),
             to_translation( "Set to drop empty containers after use.  No: Don't drop any.  - Watertight: All except watertight containers.  - All: Drop all containers." ), {
        { "no", to_translation( "No" ) },
        { "watertight", to_translation( "Watertight" ) },
        { "all", to_translation( "All" ) }
    }, "no" );
    mgr.add( "DEATHCAM", "general", to_translation( "DeathCam" ),
             to_translation( "Always: Always start deathcam.  Ask: Query upon death.  Never: Never show deathcam." ), {
        { "always", to_translation( "Always" ) },
        { "ask", to_translation( "Ask" ) },
        { "never", to_translation( "Never" ) }
    }, "ask" );
    mgr.add( "EVENT_SPAWNS", "general", to_translation( "Special event spawns" ),
             to_translation( "If not disabled, unique items and/or monsters can spawn during special events (Christmas, Halloween, etc.)" ), {
        { "off", to_translation( "Disabled" ) },
        { "items", to_translation( "Items" ) },
        { "monsters", to_translation( "Monsters" ) },
        { "both", to_translation( "Both" ) }
    }, "off" );
}

} // namespace

void options_manager::add_options_general()
{
    const auto line = [this]() {
        add_empty_line( "general" );
    };

    add( "DEF_CHAR_NAME", "general", to_translation( "Default character name" ),
         to_translation( "Set a default character name that will be used instead of a random name on character creation." ),
         "", 30 );
    line();
    add_option_group( "general", Group( "auto_pick_opts", to_translation( "Auto pickup options" ),
                                        to_translation( "Options regarding auto pickup." ) ),
    [this]( const std::string & ) {
        add_general_auto_pickup( *this );
    } );
    line();
    add_option_group( "general", Group( "auto_feat_opts", to_translation( "Auto features options" ),
                                        to_translation( "Options regarding auto features." ) ),
    [this]( const std::string & ) {
        add_general_auto_features( *this );
    } );
    line();
    add_option_group( "general", Group( "player_safe_opts", to_translation( "Player safety options" ),
                                        to_translation( "Options regarding player safety." ) ),
    [this]( const std::string & ) {
        add_general_safety( *this );
    } );
    line();
    add_option_group( "general", Group( "safe_mode_opts", to_translation( "Safe mode options" ),
                                        to_translation( "Options regarding safe mode." ) ),
    [this]( const std::string & ) {
        add_general_safemode( *this );
    } );
    line();
    add( "TURN_DURATION", "general", to_translation( "Realtime turn progression" ),
         to_translation( "If higher than 0, monsters will take periodic gameplay turns.  This value is the delay between each turn, in seconds.  Works best with Safe Mode disabled.  0 = disabled." ),
         0.0, 10.0, 0.0, 0.05 );
    line();
    add_option_group( "general", Group( "auto_save_opts", to_translation( "Autosave options" ),
                                        to_translation( "Options regarding autosave." ) ),
    [this]( const std::string & ) {
        add_general_autosave_and_notes( *this );
    } );
    line();
    add_option_group( "general", Group( "auto_note_opts", to_translation( "Auto notes options" ),
                                        to_translation( "Options regarding auto notes." ) ),
    [this]( const std::string & ) {
        add_general_notes( *this );
    } );
    line();
    add_option_group( "general", Group( "soundpacks_opts", to_translation( "Soundpack options" ),
                                        to_translation( "Options regarding soundpack." ) ),
    [this]( const std::string & ) {
        const std::vector<id_and_option> soundpacks = build_soundpacks_fn_ != nullptr
                ? build_soundpacks_fn_()
                : std::vector<id_and_option>{ { "Menu_Sound_Test", to_translation( "Menu_Sound_Test" ) } };
        add_general_sound( *this, soundpacks );
    } );
    line();
    add_option_group( "general", Group( "misc_general_opts", to_translation( "Misc Options" ),
                                        to_translation( "Miscellaneous options." ) ),
    [this]( const std::string & ) {
        add_general_misc( *this );
    } );
    line();
    add( "WORLD_COMPRESSION2", "general", to_translation( "World data compression" ),
         to_translation( "If true, new worlds store data in a compressed format." ), true );
}
