#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

static const bionic_id bio_painkiller( "bio_painkiller" );
static const efftype_id effect_assisted( "assisted" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_under_operation( "under_operation" );
static const fault_id fault_bionic_salvaged( "fault_bionic_salvaged" );
static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const json_character_flag json_flag_NO_CBM_INSTALLATION( "NO_CBM_INSTALLATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const requirement_id requirement_data_anesthetic( "anesthetic" );
static const skill_id skill_computer( "computer" );
static const skill_id skill_electronics( "electronics" );
static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_mechanics( "mechanics" );
static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );
static const trait_id trait_MASOCHIST_MED( "MASOCHIST_MED" );
static const trait_id trait_PROF_AUTODOC( "PROF_AUTODOC" );
static const trait_id trait_PROF_MED( "PROF_MED" );
static const trait_id trait_THRESH_MEDICAL( "THRESH_MEDICAL" );

bool ccb::domains::character::has_enough_anesth( const Character &char_self,  const itype &cbm,
        Character &patient )
{
    if( !cbm.bionic ) {
        debugmsg( "has_enough_anesth( const itype *cbm ): %s is not a bionic", cbm.get_id().str() );
        return false;
    }

    if( patient.has_bionic( bio_painkiller ) || patient.has_flag( json_flag_PAIN_IMMUNE ) ||
        patient.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ||
        char_self.has_trait( trait_DEBUG_BIONICS ) ) {
        return true;
    }

    const int weight = units::to_kilogram( ccb::domains::character::bodyweight( patient ) ) / 10;
    const requirement_data req_anesth = *requirement_data_anesthetic *
                                        cbm.bionic->difficulty * 2 * weight;

    return req_anesth.can_make_with_inventory( ( &char_self ), char_self.crafting_inventory(),
            is_crafting_component );
}

void ccb::domains::character::consume_anesth_requirement( Character &char_self,  const itype &cbm,
        Character &patient )
{
    const int weight = units::to_kilogram( ccb::domains::character::bodyweight( patient ) ) / 10;
    const requirement_data req_anesth = *requirement_data_anesthetic *
                                        cbm.bionic->difficulty * 2 * weight;
    for( const auto &e : req_anesth.get_components() ) {
        char_self.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : req_anesth.get_tools() ) {
        ccb::domains::character::consume_tools( char_self,  e );
    }
    char_self.invalidate_crafting_inventory();
}

void ccb::domains::character::consume_installation_requirement( Character &char_self,
        const bionic_id &bid )
{
    for( const auto &e : bid->installation_requirement->get_components() ) {
        char_self.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : bid->installation_requirement->get_tools() ) {
        ccb::domains::character::consume_tools( char_self,  e );
    }
    char_self.invalidate_crafting_inventory();
}

// bionic manipulation adjusted skill
float ccb::domains::character::bionics_adjusted_skill( const Character &char_self,  bool autodoc,
        int skill_level )
{
    int pl_skill = ccb::domains::character::bionics_pl_skill( char_self,  autodoc, skill_level );

    // for chance_of_success calculation, shift skill down to a float between ~0.4 - 30
    float adjusted_skill = static_cast<float>( pl_skill ) - std::min( static_cast<float>( 40 ),
                           static_cast<float>( pl_skill ) - static_cast<float>( pl_skill ) / static_cast<float>( 10.0 ) );
    adjusted_skill += char_self.get_effect_int( effect_assisted );
    adjusted_skill *= ccb::domains::character::env_surgery_bonus( char_self,  1 );
    return adjusted_skill;
}

int ccb::domains::character::bionics_pl_skill( const Character &char_self,  bool autodoc,
        int skill_level )
{
    skill_id most_important_skill;
    skill_id important_skill;
    skill_id least_important_skill;

    if( autodoc ) {
        most_important_skill = skill_firstaid;
        important_skill = skill_computer;
        least_important_skill = skill_electronics;
    } else {
        most_important_skill = skill_electronics;
        important_skill = skill_firstaid;
        least_important_skill = skill_mechanics;
    }

    float pl_skill;
    if( skill_level == -1 ) {
        pl_skill = char_self.get_int()                                  * 4 +
                   ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,
                           most_important_skill )  * 4 +
                   ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,
                           important_skill )       * 3 +
                   ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,
                           least_important_skill ) * 1;
    } else {
        // override chance as though all values were skill_level if it is provided
        pl_skill = 12 * skill_level;
    }

    // Medical residents have some idea what they're doing
    if( char_self.has_trait( trait_PROF_MED ) ) {
        pl_skill += 3;
    }

    // People trained in bionics gain an additional advantage towards using it
    if( char_self.has_trait( trait_PROF_AUTODOC ) ) {
        pl_skill += 7;
    }
    return round( pl_skill );
}

int bionic_success_chance( bool autodoc, int skill_level, int difficulty, const Character &target )
{
    return ccb::internal::bionics_split::bionic_manip_cos(
               target, ccb::domains::character::bionics_adjusted_skill( target, autodoc, skill_level ),
               difficulty );
}

// bionic manipulation chance of success
int ccb::internal::bionics_split::bionic_manip_cos(
    const Character &char_self, float adjusted_skill, int bionic_difficulty )
{
    const Character *const player_character =
        ( char_self.world() != nullptr && char_self.world()->primary_character() != nullptr ) ?
        char_self.world()->primary_character() : &char_self;
    if( player_character->has_trait( trait_DEBUG_BIONICS ) ||
        player_character->has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
        return 100;
    }

    int chance_of_success = 0;
    // we will base chance_of_success on a ratio of skill and difficulty
    // when skill=difficulty, this gives us 1.  skill < difficulty gives a fraction.
    float skill_difficulty_parameter = static_cast<float>( adjusted_skill /
                                       ( 4.0 * bionic_difficulty ) );

    // when skill == difficulty, chance_of_success is 50%. Chance of success drops quickly below that
    // to reserve bionics for characters with the appropriate skill.  For more difficult bionics, the
    // curve flattens out just above 80%
    chance_of_success = static_cast<int>( ( 100 * skill_difficulty_parameter ) /
                                          ( skill_difficulty_parameter + std::sqrt( 1 / skill_difficulty_parameter ) ) );

    return chance_of_success;
}

ret_val<void> ccb::domains::character::is_installable( const Character &char_self,  const item *it,
        const bool by_autodoc )
{
    const itype *itemtype = it->type;
    const bionic_id &bid = itemtype->bionic->id;

    const auto has_trait_lambda = [&char_self]( const trait_id & candidate ) {
        return char_self.has_trait( candidate );
    };

    if( it->has_flag( flag_FILTHY ) ) {
        // NOLINTNEXTLINE(cata-text-style): single space after the period for symmetry
        const std::string msg = by_autodoc ? _( "/!\\ CBM is highly contaminated. /!\\" ) :
                                _( "CBM is filthy." );
        return ret_val<void>::make_failure( msg );
    } else if( it->has_flag( flag_NO_STERILE ) ) {
        const std::string msg = by_autodoc ?
                                // NOLINTNEXTLINE(cata-text-style): single space after the period for symmetry
                                _( "/!\\ CBM is not sterile. /!\\ Please use autoclave to sterilize." ) :
                                _( "CBM is not sterile." );
        return ret_val<void>::make_failure( msg );
    } else if( ccb::domains::items::has_fault( *( it ),  fault_bionic_salvaged ) ) {
        return ret_val<void>::make_failure( _( "CBM already deployed.  Please reset to factory state." ) );
    } else if( char_self.has_bionic( bid ) && !bid->dupes_allowed ) {
        return ret_val<void>::make_failure( _( "CBM is already installed." ) );
    } else if( !ccb::domains::character::can_install_cbm_on_bp( char_self,
               get_occupied_bodyparts( bid ) ) ) {
        return ret_val<void>::make_failure( _( "CBM not compatible with patient's body." ) );
    } else if( std::any_of( bid->mutation_conflicts.begin(), bid->mutation_conflicts.end(),
                            has_trait_lambda ) ) {
        return ret_val<void>::make_failure( _( "CBM not compatible with patient's body." ) );
    } else if( bid->upgraded_bionic &&
               !char_self.has_bionic( bid->upgraded_bionic ) &&
               ccb::domains::items::is_upgrade( *( it ) ) ) {
        return ret_val<void>::make_failure( _( "No base version installed." ) );
    } else if( bid->required_bionic &&
               !char_self.has_bionic( bid->required_bionic ) ) {
        return ret_val<void>::make_failure( _( "CBM requires prior installation of %s." ),
                                            bid->required_bionic.obj().name );
    } else if( std::any_of( bid->available_upgrades.begin(),
                            bid->available_upgrades.end(),
    [&char_self]( const bionic_id & b ) {
    return char_self.has_bionic( b );
    } ) ) {
        return ret_val<void>::make_failure( _( "Superior version installed." ) );
    }

    if( !bid->replaced_bodyparts.empty() ) {
        std::vector<std::string> conflicts;
        for( const bionic_id &installed : ccb::domains::character::get_bionics( char_self ) ) {
            for( const bodypart_str_id &bp : bid->replaced_bodyparts ) {
                if( installed->replaced_bodyparts.count( bp ) > 0 ) {
                    conflicts.push_back( installed->name.translated() );
                    break;
                }
            }
        }

        if( !conflicts.empty() ) {
            return ret_val<void>::make_failure( _( "CBM conflicts with: %s." ), string_join( conflicts,
                                                ", " ) );
        }
    }

    return ret_val<void>::make_success( std::string() );
}

bool ccb::domains::character::can_install_bionics( const Character &char_self,  const itype &type,
        Character &installer, bool autodoc,
        int skill_level )
{
    if( !type.bionic ) {
        debugmsg( "Tried to install NULL bionic" );
        return false;
    }
    const character_action_guard patient_lifetime( const_cast<Character &>( char_self ) );
    const character_action_guard installer_lifetime( installer );
    if( !ccb::sim::scripting::domain_script_port( char_self.world() ).dispatch_befor_installs_cbm(
            char_self, installer, type.bionic->id.str(), autodoc ) ||
        !patient_lifetime || !installer_lifetime ) {
        return false;
    }
    if( char_self.has_trait( trait_DEBUG_BIONICS ) ||
        char_self.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
        return true;
    }
    if( char_self.is_mounted() ) {
        return false;
    }
    if( char_self.has_flag( json_flag_NO_CBM_INSTALLATION ) ) {
        return false;
    }

    const bionic_id &bioid = type.bionic->id;
    const int difficult = type.bionic->difficulty;

    // if we're doing self install
    const bool controlled = installer.world() != nullptr && installer.world()->controls() != nullptr ?
                            installer.world()->controls()->controlled( installer ) :
                            installer.has_native_player_control();
    if( !autodoc && controlled ) {
        return ccb::domains::character::has_enough_anesth( installer,  type ) &&
               ccb::domains::character::has_installation_requirement( installer,  bioid );
    }

    int chance_of_success = bionic_success_chance( autodoc, skill_level, difficult, installer );

    std::vector<std::string> conflicting_muts;
    for( const trait_id &mid : bioid->canceled_mutations ) {
        if( char_self.has_trait( mid ) ) {
            conflicting_muts.push_back( char_self.mutation_name( mid ) );
        }
    }

    if( !conflicting_muts.empty() &&
        !ccb::sim::prompts::confirm_actor_yn_or_decline(
            char_self, "bionics::install_conflicts",
            string_format(
                _( "Installing this bionic will remove the conflicting traits: %s.  Continue anyway?" ),
                enumerate_as_string( conflicting_muts ) ) ) ) {
        return false;
    }

    const std::map<bodypart_id, int> &issues = ccb::domains::character::bionic_installation_issues(
                char_self,  bioid );
    // show all requirements which are not satisfied
    if( !issues.empty() ) {
        std::string detailed_info;
        for( const std::pair<const bodypart_id, int> &elem : issues ) {
            //~ <Body part name>: <number of slots> more slot(s) needed.
            detailed_info += string_format( _( "\n%s: %i more slot(s) needed." ),
                                            body_part_name_as_heading( elem.first, 1 ),
                                            elem.second );
        }
        const std::string popup_msg_ = string_format(
                                           _( "Not enough space for bionic installation!%s" ), detailed_info );
        if( ccb::sim::prompts::notify_gameplay_popup( "bionics::install_no_space", popup_msg_ ) ) {
            ccb::sim::messages::push( char_self.world(),  m_info, "%s", popup_msg_ );
        }
        return false;
    }

    const Character &player_character =
        ( char_self.world() != nullptr && char_self.world()->primary_character() != nullptr ) ?
        *char_self.world()->primary_character() : char_self;
    if( chance_of_success >= 100 ) {
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                player_character, "bionics::install_confirm",
                _( "Are you sure you wish to install the selected bionic?" ) ) ) {
            return false;
        }
    } else {
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                player_character, "bionics::install_risk",
                string_format(
                    _( "WARNING: %i percent chance of failure that may result in damage, pain, or a faulty installation!  Continue anyway?" ),
                    ( 100 - chance_of_success ) ) ) ) {
            return false;
        }
    }

    return true;
}

float ccb::domains::character::env_surgery_bonus( const Character &char_self,  int radius )
{
    float bonus = 1.0f;
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return bonus;
    }
    map &here = char_self.world()->current_map();
    for( const tripoint_bub_ms &cell : here.points_in_radius( char_self.pos_bub(), radius ) ) {
        const furn_id &f = here.furn( cell );
        if( f->surgery_skill_multiplier ) {
            bonus = std::max( bonus, *f->surgery_skill_multiplier );
        }
    }
    return bonus;
}

bool ccb::domains::character::install_bionics( Character &char_self,  const itype &type,
        Character &installer, bool autodoc,
        int skill_level, const std::optional<item> &source_item )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    if( !type.bionic ) {
        debugmsg( "Tried to install NULL bionic" );
        return false;
    }

    const bionic_id &bioid = type.bionic->id;
    const bionic_id &upbioid = bioid->upgraded_bionic;
    const int difficulty = type.bionic->difficulty;
    int pl_skill = ccb::domains::character::bionics_pl_skill( installer,  autodoc, skill_level );
    int chance_of_success = bionic_success_chance( autodoc, skill_level, difficulty, installer );

    // Practice skills only if conducting manual installation
    if( !autodoc ) {
        installer.practice( skill_electronics, static_cast<int>( ( 100 - chance_of_success ) * 1.5 ) );
        installer.practice( skill_firstaid, static_cast<int>( ( 100 - chance_of_success ) * 1.0 ) );
        installer.practice( skill_mechanics, static_cast<int>( ( 100 - chance_of_success ) * 0.5 ) );
    }

    bionic_uid upbio_uid = 0;
    // TODO: Let the player pick a bionic to upgrade (if dupes exist)
    if( std::optional<bionic *> upbio = char_self.find_bionic_by_type( upbioid ) ) {
        upbio_uid = ( *upbio )->get_uid();
    }

    int success = chance_of_success - ccb::sim::random::range( installer.world(),  0, 99 );
    if( installer.has_trait( trait_DEBUG_BIONICS ) ||
        installer.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
        ccb::domains::character::perform_install( char_self, bioid, upbio_uid, difficulty, success,
                pl_skill, "NOT_MED",
                bioid->canceled_mutations, char_self.pos_bub(), source_item );
        return static_cast<bool>( character_reference );
    }
    const std::string installer_name = installer.has_trait( trait_PROF_MED ) ||
                                       installer.has_trait( trait_PROF_AUTODOC ) ? installer.disp_name( true ) : "NOT_MED";

    char_self.assign_activity( bionic_operation_activity_actor( true, success, autodoc, pl_skill,
                               difficulty, bioid, upbio_uid, installer_name, source_item ) );
    if( !character_reference ) {
        return false;
    }

    for( const std::pair<const bodypart_str_id, size_t> &elem : bioid->occupied_bodyparts ) {
        char_self.add_effect( effect_under_operation, difficulty * 20_minutes, elem.first.id(), true,
                              difficulty );
        if( !character_reference ) {
            return false;
        }
    }

    return true;
}

bool ccb::domains::character::install_bionics( Character &char_self, const itype &type,
        Character &installer, bool autodoc, int skill_level )
{
    return ccb::domains::character::install_bionics( char_self, type, installer, autodoc,
            skill_level, std::nullopt );
}

void ccb::domains::character::perform_install( Character &char_self,  const bionic_id &bid,
        bionic_uid upbio_uid, int difficulty,
        int success, int pl_skill, const std::string &installer_name,
        const std::vector<trait_id> &trait_to_rem, const tripoint_bub_ms &patient_pos,
        const std::optional<item> &source_item )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    // Event callbacks can remove the installer and source item; retain owned snapshots.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::string installer_name_snapshot = installer_name;
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::optional<item> source_item_snapshot = source_item;
    // if we chop off a limb, our stored kcal should decrease proportionally
    float cached_healthy_kcal = char_self.get_healthy_kcal();

    if( success > 0 ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::installs_cbm>( char_self.getID(), bid );
        }
        if( !character_reference ) {
            return;
        }
        if( upbio_uid ) {
            if( std::optional<bionic *> upbio = char_self.find_bionic_by_uid( upbio_uid ) ) {
                const std::string bio_name = ( *upbio )->id->name.translated();
                char_self.remove_bionic( **upbio );
                if( !character_reference ) {
                    return;
                }
                //~ %1$s - name of the bionic to be upgraded (inferior), %2$s - name of the upgraded bionic (superior).
                ccb::sim::messages::push( char_self.world(),  m_good, _( "Successfully upgraded %1$s to %2$s." ),
                                          bio_name,
                                          bid.obj().name );
            } else {
                debugmsg( "Couldn't find bionic with UID %d to upgrade", upbio_uid );
            }
        } else {
            //~ %s - name of the bionic.
            ccb::sim::messages::push( char_self.world(),  m_good, _( "Successfully installed %s." ),
                                      bid.obj().name );
        }

        char_self.add_bionic( bid, 0, false, source_item_snapshot );
        if( !character_reference ) {
            return;
        }

        for( const trait_id &tid : trait_to_rem ) {
            if( char_self.has_trait( tid ) ) {
                ccb::domains::character::remove_mutation( char_self, tid );
                if( !character_reference ) {
                    return;
                }
            }
        }
        // now that bionic has been added, compare our new healthy kcal to our old healthy kcal and multiply stored kcal by the ratio
        char_self.set_stored_kcal( char_self.get_stored_kcal() *
                                   ( static_cast<float>( char_self.get_healthy_kcal() ) /
                                     cached_healthy_kcal ) );

    } else {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::fails_to_install_cbm>( char_self.getID(), bid );
        }
        if( !character_reference ) {
            return;
        }

        // for chance_of_success calculation, shift skill down to a float between ~0.4 - 30
        float adjusted_skill = static_cast<float>( pl_skill ) - std::min( static_cast<float>( 40 ),
                               static_cast<float>( pl_skill ) - static_cast<float>( pl_skill ) / static_cast<float>
                               ( 10.0 ) );
        ccb::domains::character::bionics_install_failure( char_self, bid, installer_name_snapshot,
                difficulty, success,
                adjusted_skill, patient_pos );
        if( !character_reference ) {
            return;
        }
    }
    if( !character_reference ) {
        return;
    }
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        map &here = char_self.world()->current_map();
        here.invalidate_map_cache( here.get_abs_sub().z() );
    }
}

void ccb::domains::character::perform_install( Character &char_self, const bionic_id &bid,
        bionic_uid upbio_uid, int difficulty, int success, int pl_skill,
        const std::string &installer_name, const std::vector<trait_id> &trait_to_rem,
        const tripoint_bub_ms &patient_pos )
{
    ccb::domains::character::perform_install( char_self, bid, upbio_uid, difficulty, success,
            pl_skill, installer_name, trait_to_rem, patient_pos, std::nullopt );
}

namespace
{
bool apply_faulty_cbm_failure( Character &char_self,
                               const safe_reference<Creature> &character_reference )
{
    ccb::sim::messages::push( char_self.world(),  m_bad, _( "The installation is faulty!" ) );
    std::vector<bionic_id> valid;
    std::copy_if( begin( ccb::internal::bionics_split::faulty_bionics_list() ),
                  end( ccb::internal::bionics_split::faulty_bionics_list() ), std::back_inserter( valid ),
    [&]( const bionic_id & id ) {
        return !char_self.has_bionic( id ) && !id->dupes_allowed;
    } );

    if( valid.empty() ) {
        // No unique faulty bionics left. Pick one that allows dupes
        std::copy_if( begin( ccb::internal::bionics_split::faulty_bionics_list() ),
                      end( ccb::internal::bionics_split::faulty_bionics_list() ), std::back_inserter( valid ),
        [&]( const bionic_id & id ) {
            return id->dupes_allowed;
        } );
    }

    if( valid.empty() ) {
        // Shouldn't happen unless no faulty bionic has allow_dupes=true
        debugmsg( "Couldn't find any faulty bionics to install!" );
        return true;
    }
    const bionic_id &id = random_entry( char_self.world(),  valid );
    char_self.add_bionic( id );
    if( !character_reference ) {
        return false;
    }
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send<event_type::installs_faulty_cbm>( char_self.getID(), id );
    }
    return static_cast<bool>( character_reference );
}

bool damage_operated_body_parts( Character &char_self,
                                 const safe_reference<Creature> &character_reference )
{
    std::set<bodypart_id> bp_hurt;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        if( !character_reference ) {
            return false;
        }
        if( !char_self.has_effect( effect_under_operation, bp.id() ) ||
            bp_hurt.count( bp->main_part ) > 0 ) {
            continue;
        }
        bp_hurt.emplace( bp->main_part );
        char_self.apply_damage( &char_self, bp, ccb::sim::random::range( char_self.world(), 25, 50 ),
                                true );
        if( !character_reference ) {
            return false;
        }
        ccb::domains::character::roll_critical_bionics_failure( char_self, bp );
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s is damaged." ),
                                         _( "<npcname>'s %s is damaged." ), body_part_name_accusative( bp ) );
    }
    return true;
}
} // namespace

void ccb::domains::character::bionics_install_failure( Character &char_self,  const bionic_id &bid,
        const std::string &installer,
        int difficulty, int success, float adjusted_skill, const tripoint_bub_ms &patient_pos )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    success = std::abs( success );

    int failure_level = static_cast<int>( std::sqrt( success * 4.0 * difficulty / adjusted_skill ) );
    int fail_type = failure_level > 5 ? 5 : failure_level;
    bool drop_cbm = false;
    ccb::sim::messages::push( char_self.world(),  m_neutral, _( "The installation is a failure." ) );

    if( installer != "NOT_MED" ) {
        //~"Complications" is USian medical-speak for "unintended damage from a medical procedure".
        ccb::sim::messages::push( char_self.world(),  m_neutral,
                                  _( "%s training helps to minimize the complications." ),
                                  installer );
        if( fail_type > 3 ) {
            fail_type = ccb::sim::random::range( char_self.world(),  1, 3 );
        }
    }
    if( fail_type <= 0 ) {
        ccb::sim::messages::push( char_self.world(),  m_neutral,
                                  _( "The installation fails without incident." ) );
        drop_cbm = true;
    } else if( fail_type == 1 ) {
        if( !char_self.has_flag( json_flag_PAIN_IMMUNE ) ) {
            char_self.add_msg_if_player( m_bad, _( "It really hurts!" ) );
            char_self.mod_pain( ccb::sim::random::range( char_self.world(),  10, 30 ) );
        }
        drop_cbm = true;
    } else if( fail_type == 2 || fail_type == 3 ) {
        if( !apply_faulty_cbm_failure( char_self, character_reference ) ) {
            return;
        }
    } else if( fail_type == 4 || fail_type == 5 ) {
        if( !damage_operated_body_parts( char_self, character_reference ) ) {
            return;
        }
        drop_cbm = true;
    }
    if( drop_cbm ) {
        if( !character_reference ) {
            return;
        }
        item cbm( bid->itype() );
        cbm.set_flag( flag_NO_STERILE );
        cbm.set_flag( flag_NO_PACKED );
        ccb::domains::items::set_fault( cbm,  fault_bionic_salvaged, false, nullptr, true );
        if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
            char_self.world()->current_map().add_item( patient_pos, cbm );
        }
    }
}

void ccb::domains::character::introduce_into_anesthesia( Character &char_self,
        const time_duration &duration, Character &installer,
        bool needs_anesthesia )   //used by the Autodoc
{
    if( installer.has_trait( trait_DEBUG_BIONICS ) ) {
        installer.add_msg_if_player( m_info,
                                     _( "You tell the pain to bug off and proceed with the operation." ) );
        return;
    }
    installer.add_msg_player_or_npc( m_info,
                                     _( "You set up the operation step-by-step, configuring the Autodoc to manipulate a CBM." ),
                                     _( "<npcname> sets up the operation, configuring the Autodoc to manipulate a CBM." ) );

    char_self.add_msg_player_or_npc( m_info,
                                     _( "You settle into position, sliding your right wrist into the couch's strap." ),
                                     _( "<npcname> settles into position, sliding their wrist into the couch's strap." ) );
    if( needs_anesthesia ) {
        //post-threshold medical mutants do not fear operations.
        if( char_self.has_trait( trait_THRESH_MEDICAL ) ) {
            char_self.add_msg_if_player( m_mixed,
                                         _( "You feel excited as the operation starts." ) );
        }

        char_self.add_msg_if_player( m_mixed,
                                     _( "You feel a tiny pricking sensation in your right arm, and lose all sensation before abruptly blacking out." ) );

        //post-threshold medical mutants with Deadened don't need anesthesia due to their inability to feel pain
    } else {
        //post-threshold medical mutants do not fear operations.
        if( char_self.has_trait( trait_THRESH_MEDICAL ) ) {
            char_self.add_msg_if_player( m_mixed,
                                         _( "You feel excited as the Autodoc slices painlessly into you.  You enjoy the sight of scalpels slicing you apart." ) );
        } else {
            char_self.add_msg_if_player( m_mixed,
                                         _( "You stay very, very still, focusing intently on an interesting stain on the ceiling, as the Autodoc slices painlessly into you." ) );
        }
    }

    //Pain junkies feel sorry about missed pain from operation.
    if( char_self.has_trait( trait_MASOCHIST_MED ) || char_self.has_trait( trait_CENOBITE ) ) {
        char_self.add_msg_if_player( m_mixed,
                                     _( "As your consciousness slips away, you feel regret that you won't be able to enjoy the operation." ) );
    }

    if( char_self.has_effect( effect_narcosis ) ) {
        const time_duration remaining_time = char_self.get_effect_dur( effect_narcosis );
        if( remaining_time < duration ) {
            const time_duration top_off_time = duration - remaining_time;
            char_self.add_effect( effect_narcosis, top_off_time );
            char_self.fall_asleep( top_off_time );
        }
    } else {
        char_self.add_effect( effect_narcosis, duration );
        char_self.fall_asleep( duration );
    }
}

