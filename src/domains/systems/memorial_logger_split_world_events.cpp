#include "domains/systems/memorial_logger.h"

#include "domains/systems/string_formatter.h"
#include <cstddef>
#include <istream>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/event.h"
#include "domains/systems/event_statistics.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/get_version.h"
#include "domains/items/inventory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/combat/kill_tracker.h"
#include "domains/systems/magic.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/past_games_info.h"
#include "domains/character/pimpl.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"

// IWYU pragma: no_forward_declare debug_menu::debug_menu_index
#include "domains/systems/memorial_logger_split_internal.h"

namespace
{
bool notify_teleport_and_grave_event( memorial_logger &logger, const cata::event &e,
                                      character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::exhumes_grave: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Exhumed a grave." ),
                            pgettext( "memorial_female", "Exhumed a grave." ) );
            }
            return true;
        }
        case event_type::telefrags_creature: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string victim_name = e.get<cata_variant_type::string>( "victim_name" );
                logger.add( pgettext( "memorial_male", "Telefragged a %s." ),
                            pgettext( "memorial_female", "Telefragged a %s." ),
                            victim_name );
            }
            return true;
        }
        case event_type::teleglow_teleports: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Spontaneous teleport." ),
                            pgettext( "memorial_female", "Spontaneous teleport." ) );
            }
            return true;
        }
        case event_type::teleports_into_wall: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string obstacle_name = e.get<cata_variant_type::string>( "obstacle_name" );
                logger.add( pgettext( "memorial_male", "Teleported into a %s." ),
                            pgettext( "memorial_female", "Teleported into a %s." ),
                            obstacle_name );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_bionic_and_spell_event( memorial_logger &logger, const cata::event &e,
                                    character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::fails_to_install_cbm: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string cbm_name = e.get<bionic_id>( "bionic" )->name.translated();
                logger.add( pgettext( "memorial_male", "Failed install of bionic: %s." ),
                            pgettext( "memorial_female", "Failed install of bionic: %s." ),
                            cbm_name );
            }
            return true;
        }
        case event_type::fails_to_remove_cbm: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string cbm_name = e.get<bionic_id>( "bionic" )->name.translated();
                logger.add( pgettext( "memorial_male", "Failed to remove bionic: %s." ),
                            pgettext( "memorial_female", "Failed to remove bionic: %s." ),
                            cbm_name );
            }
            return true;
        }
        case event_type::installs_cbm: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string cbm_name = e.get<bionic_id>( "bionic" )->name.translated();
                logger.add( pgettext( "memorial_male", "Installed bionic: %s." ),
                            pgettext( "memorial_female", "Installed bionic: %s." ),
                            cbm_name );
            }
            return true;
        }
        case event_type::installs_faulty_cbm: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string cbm_name = e.get<bionic_id>( "bionic" )->name.translated();
                logger.add( pgettext( "memorial_male", "Installed bad bionic: %s." ),
                            pgettext( "memorial_female", "Installed bad bionic: %s." ),
                            cbm_name );
            }
            return true;
        }
        case event_type::removes_cbm: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string cbm_name = e.get<bionic_id>( "bionic" )->name.translated();
                logger.add( pgettext( "memorial_male", "Removed bionic: %s." ),
                            pgettext( "memorial_female", "Removed bionic: %s." ),
                            cbm_name );
            }
            return true;
        }
        case event_type::character_forgets_spell: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string spell_name = e.get<spell_id>( "spell" )->name.translated();
                logger.add( pgettext( "memorial_male", "Forgot the spell %s." ),
                            pgettext( "memorial_female", "Forgot the spell %s." ),
                            spell_name );
            }
            return true;
        }
        case event_type::character_learns_spell: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string spell_name = e.get<spell_id>( "spell" )->name.translated();
                logger.add( pgettext( "memorial_male", "Learned the spell %s." ),
                            pgettext( "memorial_female", "Learned the spell %s." ),
                            spell_name );
            }
            return true;
        }
        case event_type::player_levels_spell: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string spell_name = e.get<spell_id>( "spell" )->name.translated();
                logger.add( pgettext( "memorial_male", "Gained a spell level on %s." ),
                            pgettext( "memorial_female", "Gained a spell level on %s." ),
                            spell_name );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_progression_and_status_event( memorial_logger &logger, const cata::event &e,
        character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::becomes_wanted: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Became wanted by the police!" ),
                            pgettext( "memorial_female", "Became wanted by the police!" ) );
            }
            return true;
        }
        case event_type::gains_addiction: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                addiction_id type = e.get<addiction_id>( "add_type" );
                //~ %s is addiction name
                logger.add( pgettext( "memorial_male", "Became addicted to %s." ),
                            pgettext( "memorial_female", "Became addicted to %s." ),
                            type->get_type_name().translated() );
            }
            return true;
        }
        case event_type::gains_proficiency: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                proficiency_id proficiency = e.get<proficiency_id>( "proficiency" );
                logger.add( pgettext( "memorial_male", "Gained the proficiency '%s'." ),
                            pgettext( "memorial_female", "Gained the proficiency '%s'." ),
                            proficiency->name() );
            }
            return true;
        }
        case event_type::gains_skill_level: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                int new_level = e.get<int>( "new_level" );
                if( new_level % 4 == 0 ) {
                    skill_id skill = e.get<skill_id>( "skill" );
                    logger.add( pgettext( "memorial_male",
                                          //~ %d is skill level %s is skill name
                                          "Reached skill level %1$d in %2$s." ),
                                pgettext( "memorial_female",
                                          //~ %d is skill level %s is skill name
                                          "Reached skill level %1$d in %2$s." ),
                                new_level, skill->name() );
                }
            }
            return true;
        }
        case event_type::learns_martial_art: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                matype_id mastyle = e.get<matype_id>( "martial_art" );
                //~ %s is martial art
                logger.add( pgettext( "memorial_male", "Learned %s." ),
                            pgettext( "memorial_female", "Learned %s." ),
                            mastyle->name );
            }
            return true;
        }
        case event_type::loses_addiction: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                addiction_id type = e.get<addiction_id>( "add_type" );
                //~ %s is addiction name
                logger.add( pgettext( "memorial_male", "Overcame addiction to %s." ),
                            pgettext( "memorial_female", "Overcame addiction to %s." ),
                            type->get_type_name().translated() );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_world_event( memorial_logger &logger, const cata::event &e )
{
    switch( e.type() ) {
        case event_type::angers_amigara_horrors:
            logger.add( pgettext( "memorial_male", "Angered a group of amigara horrors!" ),
                        pgettext( "memorial_female", "Angered a group of amigara horrors!" ) );
            return true;
        case event_type::awakes_dark_wyrms:
            logger.add( pgettext( "memorial_male", "Awoke a group of dark wyrms!" ),
                        pgettext( "memorial_female", "Awoke a group of dark wyrms!" ) );
            return true;
        case event_type::causes_resonance_cascade:
            logger.add( pgettext( "memorial_male", "Caused a resonance cascade." ),
                        pgettext( "memorial_female", "Caused a resonance cascade." ) );
            return true;
        case event_type::destroys_triffid_grove:
            logger.add( pgettext( "memorial_male", "Destroyed a triffid grove." ),
                        pgettext( "memorial_female", "Destroyed a triffid grove." ) );
            return true;
        case event_type::digs_into_lava:
            logger.add( pgettext( "memorial_male", "Dug a shaft into lava." ),
                        pgettext( "memorial_female", "Dug a shaft into lava." ) );
            return true;
        case event_type::dimension_travel:
            logger.add( pgettext( "memorial_male", "Traveled from '%s' to '%s'." ),
                        pgettext( "memorial_female", "Traveled from '%s' to '%s'." ),
                        e.get<dimension_id>( "from_dimension" ).c_str(),
                        e.get<dimension_id>( "to_dimension" ).c_str() );
            return true;
        case event_type::disarms_nuke:
            logger.add( pgettext( "memorial_male", "Disarmed a nuclear missile." ),
                        pgettext( "memorial_female", "Disarmed a nuclear missile." ) );
            return true;
        case event_type::eats_sewage:
            logger.add( pgettext( "memorial_male", "Ate a sewage sample." ),
                        pgettext( "memorial_female", "Ate a sewage sample." ) );
            return true;
        case event_type::fuel_tank_explodes: {
            std::string name = e.get<cata_variant_type::string>( "vehicle_name" );
            logger.add( pgettext( "memorial_male", "The fuel tank of the %s exploded!" ),
                        pgettext( "memorial_female", "The fuel tank of the %s exploded!" ),
                        name );
            return true;
        }
        case event_type::opens_portal:
            logger.add( pgettext( "memorial_male", "Opened a portal." ),
                        pgettext( "memorial_female", "Opened a portal." ) );
            return true;
        case event_type::opens_temple:
            logger.add( pgettext( "memorial_male", "Opened a strange temple." ),
                        pgettext( "memorial_female", "Opened a strange temple." ) );
            return true;
        case event_type::phase_move:
            logger.add( pgettext( "memorial_male", "Phased through an obstacle." ),
                        pgettext( "memorial_female", "Phased through an obstacle." ) );
            return true;
        case event_type::releases_subspace_specimens:
            logger.add( pgettext( "memorial_male", "Released subspace specimens." ),
                        pgettext( "memorial_female", "Released subspace specimens." ) );
            return true;
        case event_type::seals_hazardous_material_sarcophagus:
            logger.add( pgettext( "memorial_male", "Sealed a Hazardous Material Sarcophagus." ),
                        pgettext( "memorial_female", "Sealed a Hazardous Material Sarcophagus." ) );
            return true;
        case event_type::terminates_subspace_specimens:
            logger.add( pgettext( "memorial_male", "Terminated subspace specimens." ),
                        pgettext( "memorial_female", "Terminated subspace specimens." ) );
            return true;
        case event_type::triggers_alarm:
            logger.add( pgettext( "memorial_male", "Set off an alarm." ),
                        pgettext( "memorial_female", "Set off an alarm." ) );
            return true;
        default:
            return false;
    }
}

bool notify_avatar_meta_event( memorial_logger &logger, const cata::event &e,
                               const std::string &avatar_name )
{
    switch( e.type() ) {
        case event_type::avatar_dies:
            logger.add( pgettext( "memorial_male", "Died" ), pgettext( "memorial_female", "Died" ) );
            return true;
        case event_type::game_avatar_death: {
            bool suicide = e.get<bool>( "is_suicide" );
            std::string last_words = e.get<cata_variant_type::string>( "last_words" );
            if( suicide ) {
                logger.add( pgettext( "memorial_male", "%s committed suicide." ),
                            pgettext( "memorial_female", "%s committed suicide." ),
                            avatar_name );
            } else {
                logger.add( pgettext( "memorial_male", "%s was killed." ),
                            pgettext( "memorial_female", "%s was killed." ),
                            avatar_name );
            }
            if( !last_words.empty() ) {
                logger.add( pgettext( "memorial_male", "Last words: %s" ),
                            pgettext( "memorial_female", "Last words: %s" ),
                            last_words );
            }
            return true;
        }
        case event_type::game_avatar_new: {
            bool new_game = e.get<bool>( "is_new_game" );
            if( new_game ) {
                logger.add( //~ %s is player name
                    pgettext( "memorial_male", "%s began their journey into the Cataclysm." ),
                    pgettext( "memorial_female", "%s began their journey into the Cataclysm." ),
                    avatar_name );
            } else {
                logger.add( //~ %s is player name
                    pgettext( "memorial_male", "%s took over the journey through the Cataclysm." ),
                    pgettext( "memorial_female", "%s took over the journey through the Cataclysm." ),
                    avatar_name );
            }
            return true;
        }
        case event_type::npc_becomes_hostile: {
            std::string name = e.get<cata_variant_type::string>( "npc_name" );
            logger.add( pgettext( "memorial_male", "%s became hostile." ),
                        pgettext( "memorial_female", "%s became hostile." ),
                        name );
            return true;
        }
        case event_type::player_fails_conduct:
            logger.add( pgettext( "memorial_male", "Lost the conduct %s%s." ),
                        pgettext( "memorial_female", "Lost the conduct %s%s." ),
                        e.get<achievement_id>( "conduct" )->name(),
                        e.get<bool>( "achievements_enabled" ) ? "" : _( " (disabled)" ) );
            return true;
        case event_type::player_gets_achievement:
            logger.add( pgettext( "memorial_male", "Gained the achievement %s%s." ),
                        pgettext( "memorial_female", "Gained the achievement %s%s." ),
                        e.get<achievement_id>( "achievement" )->name(),
                        e.get<bool>( "achievements_enabled" ) ? "" : _( " (disabled)" ) );
            return true;
        case event_type::uses_debug_menu:
            logger.add( pgettext( "memorial_male", "Used the debug menu (%s)." ),
                        pgettext( "memorial_female", "Used the debug menu (%s)." ),
                        io::enum_to_string( e.get<debug_menu::debug_menu_index>( "debug_menu_option" ) ) );
            return true;
        default:
            return false;
    }
}

} // namespace

namespace ccb::internal::memorial_logger_split
{
bool dispatch_world_and_meta_event( memorial_logger &logger, const cata::event &e,
                                    character_id avatar_id, const std::string &avatar_name )
{
    return notify_teleport_and_grave_event( logger, e, avatar_id ) ||
           notify_bionic_and_spell_event( logger, e, avatar_id ) ||
           notify_progression_and_status_event( logger, e, avatar_id ) ||
           notify_world_event( logger, e ) ||
           notify_avatar_meta_event( logger, e, avatar_name );
}
} // namespace ccb::internal::memorial_logger_split
