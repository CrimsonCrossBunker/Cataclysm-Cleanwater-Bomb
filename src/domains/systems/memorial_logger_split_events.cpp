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

static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_jetinjector( "jetinjector" );

static const trait_id trait_CANNIBAL( "CANNIBAL" );
static const trait_id trait_PSYCHOPATH( "PSYCHOPATH" );
static const trait_id trait_SAPIOVORE( "SAPIOVORE" );

namespace
{

bool notify_item_and_mutation_event( memorial_logger &logger, const cata::event &e,
                                     character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::activates_artifact: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                std::string item_name = e.get<cata_variant_type::string>( "item_name" );
                //~ %s is artifact name
                logger.add( pgettext( "memorial_male", "Activated the %s." ),
                            pgettext( "memorial_female", "Activated the %s." ),
                            item_name );
            }
            return true;
        }
        case event_type::activates_mininuke: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Activated a mininuke." ),
                            pgettext( "memorial_female", "Activated a mininuke." ) );
            }
            return true;
        }
        case event_type::administers_mutagen: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                mutagen_technique technique = e.get<mutagen_technique>( "technique" );
                switch( technique ) {
                    case mutagen_technique::consumed_mutagen:
                        logger.add( pgettext( "memorial_male", "Consumed mutagen." ),
                                    pgettext( "memorial_female", "Consumed mutagen." ) );
                        break;
                    case mutagen_technique::injected_mutagen:
                        logger.add( pgettext( "memorial_male", "Injected mutagen." ),
                                    pgettext( "memorial_female", "Injected mutagen." ) );
                        break;
                    case mutagen_technique::consumed_purifier:
                        logger.add( pgettext( "memorial_male", "Consumed purifier." ),
                                    pgettext( "memorial_female", "Consumed purifier." ) );
                        break;
                    case mutagen_technique::injected_purifier:
                        logger.add( pgettext( "memorial_male", "Injected purifier." ),
                                    pgettext( "memorial_female", "Injected purifier." ) );
                        break;
                    case mutagen_technique::injected_smart_purifier:
                        logger.add( pgettext( "memorial_male", "Injected smart purifier." ),
                                    pgettext( "memorial_female", "Injected smart purifier." ) );
                        break;
                    case mutagen_technique::num_mutagen_techniques:
                        break;
                }
            }
            return true;
        }
        case event_type::consumes_marloss_item: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                const itype *it = item_controller->find_template(
                                      e.get<cata_variant_type::itype_id>( "itype" ) );
                std::string itname = it->nname( 1 );
                logger.add( pgettext( "memorial_male", "Consumed a %s." ),
                            pgettext( "memorial_female", "Consumed a %s." ), itname );
            }
            return true;
        }
        case event_type::crosses_marloss_threshold: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Opened the Marloss Gateway." ),
                            pgettext( "memorial_female", "Opened the Marloss Gateway." ) );
            }
            return true;
        }
        case event_type::crosses_mutation_threshold: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                mutation_category_id category_id =
                    e.get<cata_variant_type::mutation_category_id>( "category" );
                const mutation_category_trait &category =
                    mutation_category_trait::get_category( category_id );
                logger.add( category.memorial_message_male(),
                            category.memorial_message_female() );
            }
            return true;
        }
        case event_type::crosses_mycus_threshold: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Became one with the Mycus." ),
                            pgettext( "memorial_female", "Became one with the Mycus." ) );
            }
            return true;
        }
        case event_type::evolves_mutation: {
            character_id ch = e.get<character_id>( "character" );
            const ccb::sim::WorldRuntime *const wr = logger.world();
            if( ch == avatar_id && wr != nullptr && wr->primary_avatar() != nullptr ) {
                trait_id from = e.get<trait_id>( "from_trait" );
                trait_id to = e.get<trait_id>( "to_trait" );
                const Character &u = wr->u();
                logger.add( pgettext( "memorial_male", "'%s' mutation turned into '%s'" ),
                            pgettext( "memorial_female", "'%s' mutation turned into '%s'" ),
                            u.mutation_name( from ), u.mutation_name( to ) );
            }
            return true;
        }
        case event_type::gains_mutation: {
            character_id ch = e.get<character_id>( "character" );
            const ccb::sim::WorldRuntime *const wr = logger.world();
            if( ch == avatar_id && wr != nullptr && wr->primary_avatar() != nullptr ) {
                trait_id trait = e.get<trait_id>( "trait" );
                logger.add( pgettext( "memorial_male", "Gained the mutation '%s'." ),
                            pgettext( "memorial_female", "Gained the mutation '%s'." ),
                            wr->u().mutation_name( trait ) );
            }
            return true;
        }
        case event_type::loses_mutation: {
            character_id ch = e.get<character_id>( "character" );
            const ccb::sim::WorldRuntime *const wr = logger.world();
            if( ch == avatar_id && wr != nullptr && wr->primary_avatar() != nullptr ) {
                trait_id trait = e.get<trait_id>( "trait" );
                logger.add( pgettext( "memorial_male", "Lost the mutation '%s'." ),
                            pgettext( "memorial_female", "Lost the mutation '%s'." ),
                            wr->u().mutation_name( trait ) );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_avatar_health_event( memorial_logger &logger, const cata::event &e,
                                 character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::broken_bone: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                bodypart_id part = e.get<bodypart_id>( "part" );
                //~ %s is bodypart
                logger.add( pgettext( "memorial_male", "Broke his %s." ),
                            pgettext( "memorial_female", "Broke her %s." ),
                            body_part_name( part ) );
            }
            return true;
        }
        case event_type::broken_bone_mends: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                bodypart_id part = e.get<bodypart_id>( "part" );
                //~ %s is bodypart
                logger.add( pgettext( "memorial_male", "Broken %s began to mend." ),
                            pgettext( "memorial_female", "Broken %s began to mend." ),
                            body_part_name( part ) );
            }
            return true;
        }
        case event_type::dermatik_eggs_hatch: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Dermatik eggs hatched." ),
                            pgettext( "memorial_female", "Dermatik eggs hatched." ) );
            }
            return true;
        }
        case event_type::dermatik_eggs_injected: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Injected with dermatik eggs." ),
                            pgettext( "memorial_female", "Injected with dermatik eggs." ) );
            }
            return true;
        }
        case event_type::falls_asleep_from_exhaustion: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Succumbed to lack of sleep." ),
                            pgettext( "memorial_female", "Succumbed to lack of sleep." ) );
            }
            return true;
        }
        case event_type::throws_up: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Threw up." ),
                            pgettext( "memorial_female", "Threw up." ) );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_avatar_death_cause_event( memorial_logger &logger, const cata::event &e,
                                      character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::dies_from_asthma_attack: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Succumbed to an asthma attack." ),
                            pgettext( "memorial_female", "Succumbed to an asthma attack." ) );
            }
            return true;
        }
        case event_type::dies_from_drug_overdose: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                efftype_id effect = e.get<efftype_id>( "effect" );
                if( effect == effect_datura ) {
                    logger.add( pgettext( "memorial_male", "Died of datura overdose." ),
                                pgettext( "memorial_female", "Died of datura overdose." ) );
                } else if( effect == effect_jetinjector ) {
                    logger.add( pgettext( "memorial_male", "Died of a healing stimulant overdose." ),
                                pgettext( "memorial_female", "Died of a healing stimulant overdose." ) );
                } else if( effect == effect_adrenaline ) {
                    logger.add( pgettext( "memorial_male", "Died of adrenaline overdose." ),
                                pgettext( "memorial_female", "Died of adrenaline overdose." ) );
                } else if( effect == effect_drunk ) {
                    logger.add( pgettext( "memorial_male", "Died of an alcohol overdose." ),
                                pgettext( "memorial_female", "Died of an alcohol overdose." ) );
                } else {
                    logger.add( pgettext( "memorial_male", "Died of a drug overdose." ),
                                pgettext( "memorial_female", "Died of a drug overdose." ) );
                }
            }
            return true;
        }
        case event_type::dies_from_bleeding: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Bled to death." ),
                            pgettext( "memorial_female", "Bled to death." ) );
            }
            return true;
        }
        case event_type::dies_from_hypovolemia: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Died of hypovolemic shock." ),
                            pgettext( "memorial_female", "Died of hypovolemic shock." ) );
            }
            return true;
        }
        case event_type::dies_from_redcells_loss: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Died from loss of red blood cells." ),
                            pgettext( "memorial_female", "Died from loss of red blood cells." ) );
            }
            return true;
        }
        case event_type::dies_of_infection: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Succumbed to the infection." ),
                            pgettext( "memorial_female", "Succumbed to the infection." ) );
            }
            return true;
        }
        case event_type::dies_of_starvation: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Died of starvation." ),
                            pgettext( "memorial_female", "Died of starvation." ) );
            }
            return true;
        }
        case event_type::dies_of_thirst: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                logger.add( pgettext( "memorial_male", "Died of thirst." ),
                            pgettext( "memorial_female", "Died of thirst." ) );
            }
            return true;
        }
        default:
            return false;
    }
}

bool notify_combat_and_effect_event( memorial_logger &logger, const cata::event &e,
                                     const Character &player_character, character_id avatar_id )
{
    switch( e.type() ) {
        case event_type::buries_corpse: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                const mtype &corpse_type = e.get<mtype_id>( "corpse_type" ).obj();
                std::string corpse_name = e.get<cata_variant_type::string>( "corpse_name" );
                if( corpse_name.empty() ) {
                    if( corpse_type.has_flag( mon_flag_HUMAN ) ) {
                        logger.add( pgettext( "memorial_male",
                                              "You buried an unknown victim of the Cataclysm." ),
                                    pgettext( "memorial_female",
                                              "You buried an unknown victim of The Cataclysm." ) );
                    }
                } else {
                    logger.add( pgettext( "memorial_male", "You buried %s." ),
                                pgettext( "memorial_female", "You buried %s." ),
                                corpse_name );
                }
            }
            return true;
        }
        case event_type::character_gains_effect: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                const effect_type &type = e.get<efftype_id>( "effect" ).obj();
                const std::string male_message = type.get_apply_memorial_log(
                                                     effect_type::memorial_gender::male );
                const std::string female_message = type.get_apply_memorial_log(
                                                       effect_type::memorial_gender::female );
                if( !male_message.empty() || !female_message.empty() ) {
                    logger.add( male_message, female_message );
                }
            }
            return true;
        }
        case event_type::character_kills_character: {
            character_id ch = e.get<character_id>( "killer" );
            if( ch == avatar_id ) {
                std::string name = e.get<cata_variant_type::string>( "victim_name" );
                bool cannibal = player_character.has_trait( trait_CANNIBAL );
                bool psycho = player_character.has_trait( trait_PSYCHOPATH );
                if( player_character.has_trait( trait_SAPIOVORE ) ) {
                    logger.add( pgettext( "memorial_male",
                                          "Caught and killed an ape.  Prey doesn't have a name." ),
                                pgettext( "memorial_female",
                                          "Caught and killed an ape.  Prey doesn't have a name." ) );
                } else if( psycho && cannibal ) {
                    logger.add( pgettext( "memorial_male",
                                          "Killed a delicious-looking innocent, %s, in cold blood." ),
                                pgettext( "memorial_female",
                                          "Killed a delicious-looking innocent, %s, in cold blood." ),
                                name );
                } else if( psycho ) {
                    logger.add( pgettext( "memorial_male",
                                          "Killed an innocent, %s, in cold blood.  They were weak." ),
                                pgettext( "memorial_female",
                                          "Killed an innocent, %s, in cold blood.  They were weak." ),
                                name );
                } else if( cannibal ) {
                    logger.add( pgettext( "memorial_male", "Killed an innocent, %s." ),
                                pgettext( "memorial_female", "Killed an innocent, %s." ),
                                name );
                } else {
                    logger.add( pgettext( "memorial_male",
                                          "Killed an innocent person, %s, in cold blood and "
                                          "felt terrible afterwards." ),
                                pgettext( "memorial_female",
                                          "Killed an innocent person, %s, in cold blood and "
                                          "felt terrible afterwards." ),
                                name );
                }
            }
            return true;
        }
        case event_type::character_kills_monster: {
            character_id ch = e.get<character_id>( "killer" );
            if( ch == avatar_id ) {
                mtype_id victim_type = e.get<mtype_id>( "victim_type" );
                if( victim_type->get_total_difficulty() >= 30 ) {
                    logger.add( pgettext( "memorial_male", "Killed a %s." ),
                                pgettext( "memorial_female", "Killed a %s." ),
                                victim_type->nname() );
                }
            }
            return true;
        }
        case event_type::character_loses_effect: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                const effect_type &type = e.get<efftype_id>( "effect" ).obj();
                const std::string male_message = type.get_remove_memorial_log(
                                                     effect_type::memorial_gender::male );
                const std::string female_message = type.get_remove_memorial_log(
                                                       effect_type::memorial_gender::female );
                if( !male_message.empty() || !female_message.empty() ) {
                    logger.add( male_message, female_message );
                }
            }
            return true;
        }
        case event_type::character_triggers_trap: {
            character_id ch = e.get<character_id>( "character" );
            if( ch == avatar_id ) {
                trap_str_id trap = e.get<trap_str_id>( "trap" );
                if( trap->has_memorial_msg() ) {
                    logger.add( trap->memorial_msg( true ), trap->memorial_msg( false ) );
                }
            }
            return true;
        }
        default:
            return false;
    }
}
} // namespace

namespace ccb::internal::memorial_logger_split
{
bool dispatch_health_and_combat_event( memorial_logger &logger, const cata::event &e,
                                       const Character &player_character,
                                       character_id avatar_id )
{
    return notify_item_and_mutation_event( logger, e, avatar_id ) ||
           notify_avatar_health_event( logger, e, avatar_id ) ||
           notify_avatar_death_cause_event( logger, e, avatar_id ) ||
           notify_combat_and_effect_event( logger, e, player_character, avatar_id );
}
} // namespace ccb::internal::memorial_logger_split
