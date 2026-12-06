#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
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
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"

static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_operating( "operating" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_under_operation( "under_operation" );
static const fault_id fault_bionic_salvaged( "fault_bionic_salvaged" );
static const itype_id itype_anesthetic( "anesthetic" );
static const itype_id itype_burnt_out_bionic( "burnt_out_bionic" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );
static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );

void ccb::domains::character::roll_critical_bionics_failure( Character &char_self,  const bodypart_id &bp )
{
    const bodypart_id bp_to_hurt = bp->main_part;
    if( ccb::sim::random::chance( char_self.world(),  char_self.get_part_hp_cur( bp_to_hurt ) / 4 ) ) {
        char_self.set_part_hp_cur( bp_to_hurt, 0 );
    }
}

void ccb::domains::character::bionics_uninstall_failure( Character &char_self,  int difficulty, int success, float adjusted_skill )
{
    // "success" should be passed in as a negative integer representing how far off we
    // were for a successful removal.  We use this to determine consequences for failing.
    success = std::abs( success );

    // failure level is decided by how far off the character was from a successful removal, and
    // this is scaled up or down by the ratio of difficulty/skill.  At high skill levels (or low
    // difficulties), only minor consequences occur.  At low skill levels, severe consequences
    // are more likely.
    const int failure_level = static_cast<int>( std::sqrt( success * 4.0 * difficulty /
        adjusted_skill ) );
    const int fail_type = std::min( 5, failure_level );

    if( fail_type <= 0 ) {
        ccb::sim::messages::push( char_self.world(),  m_neutral,
                                  _( "The removal fails without incident." ) );
        return;
    }

    ccb::sim::messages::push( char_self.world(),  m_neutral, _( "The removal is a failure." ) );
    std::set<bodypart_id> bp_hurt;
    switch( fail_type ) {
        case 1:
            if( !char_self.has_flag( json_flag_PAIN_IMMUNE ) ) {
                char_self.add_msg_if_player( m_bad, _( "It really hurts!" ) );
                char_self.mod_pain( ccb::sim::random::range( char_self.world(),  10, 30 ) );
            }
            break;

        case 2:
        case 3:
            for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
                if( char_self.has_effect( effect_under_operation, bp.id() ) ) {
                    if( bp_hurt.count( bp->main_part ) > 0 ) {
                        continue;
                    }
                    bp_hurt.emplace( bp->main_part );
                    char_self.apply_damage( ( &char_self ), bp, ccb::sim::random::range( char_self.world(),  5, 10 ),
                                            true );
                    char_self.add_msg_player_or_npc( m_bad, _( "Your %s is damaged." ),
                                                     _( "<npcname>'s %s is damaged." ),
                                                     body_part_name_accusative( bp ) );
                }
            }
            break;

        case 4:
        case 5:
            for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
                if( char_self.has_effect( effect_under_operation, bp.id() ) ) {
                    if( bp_hurt.count( bp->main_part ) > 0 ) {
                        continue;
                    }
                    bp_hurt.emplace( bp->main_part );

                    char_self.apply_damage( ( &char_self ), bp, ccb::sim::random::range( char_self.world(),  25, 50 ),
                                            true );
                    ccb::domains::character::roll_critical_bionics_failure( char_self,  bp );

                    char_self.add_msg_player_or_npc( m_bad, _( "Your %s is severely damaged." ),
                                           _( "<npcname>'s %s is severely damaged." ),
                                           body_part_name_accusative( bp ) );
                }
            }
            break;
    }

}

void ccb::domains::character::bionics_uninstall_failure( Character &char_self,  monster &installer, Character &patient, int difficulty,
        int success, float adjusted_skill )
{
    const map *const here = ( char_self.world() != nullptr &&
                              char_self.world()->active_map_context() != nullptr ) ?
                            &char_self.world()->current_map() : nullptr;

    // "success" should be passed in as a negative integer representing how far off we
    // were for a successful removal.  We use this to determine consequences for failing.
    success = std::abs( success );

    // failure level is decided by how far off the monster was from a successful removal, and
    // this is scaled up or down by the ratio of difficulty/skill.  At high skill levels (or low
    // difficulties), only minor consequences occur.  At low skill levels, severe consequences
    // are more likely.
    const int failure_level = static_cast<int>( std::sqrt( success * 4.0 * difficulty /
        adjusted_skill ) );
    const int fail_type = std::min( 5, failure_level );

    bool u_see = here != nullptr && char_self.sees( *here, patient );

    if( u_see ||
        ( patient.world() != nullptr && &patient == patient.world()->primary_character() ) ) {
        if( fail_type <= 0 ) {
            ccb::sim::messages::push( char_self.world(),  m_neutral,
                                      _( "The removal fails without incident." ) );
            return;
        }
        switch( ccb::sim::random::range( char_self.world(),  1, 5 ) ) {
            case 1:
                ccb::sim::messages::push( char_self.world(),  m_mixed, _( "The %s flub the operation." ),
                                          installer.name() );
                break;
            case 2:
                ccb::sim::messages::push( char_self.world(),  m_mixed, _( "The %s messes up the operation." ),
                                          installer.name() );
                break;
            case 3:
                ccb::sim::messages::push( char_self.world(),  m_mixed, _( "The operation fails." ) );
                break;
            case 4:
                ccb::sim::messages::push( char_self.world(),  m_mixed, _( "The operation is a failure." ) );
                break;
            case 5:
                ccb::sim::messages::push( char_self.world(),  m_mixed, _( "The %s screws up the operation." ),
                                          installer.name() );
                break;
        }
    }
    std::set<bodypart_id> bp_hurt;
    switch( fail_type ) {
        case 1:
            if( !char_self.has_flag( json_flag_PAIN_IMMUNE ) ) {
                patient.add_msg_if_player( m_bad, _( "It really hurts!" ) );
                patient.mod_pain( ccb::sim::random::range( char_self.world(),  10, 30 ) );
            }
            break;

        case 2:
        case 3:
            for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
                if( char_self.has_effect( effect_under_operation, bp.id() ) ) {
                    if( bp_hurt.count( bp->main_part ) > 0 ) {
                        continue;
                    }
                    bp_hurt.emplace( bp->main_part );
                    patient.apply_damage( ( &char_self ), bp, ccb::sim::random::range( char_self.world(),
                                          failure_level, failure_level * 2 ), true );
                    if( u_see ) {
                        patient.add_msg_player_or_npc( m_bad, _( "Your %s is damaged." ), _( "<npcname>'s %s is damaged." ),
                                                       body_part_name_accusative( bp ) );
                    }
                }
            }
            break;

        case 4:
        case 5:
            for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
                if( char_self.has_effect( effect_under_operation, bp.id() ) ) {
                    if( bp_hurt.count( bp->main_part ) > 0 ) {
                        continue;
                    }
                    bp_hurt.emplace( bp->main_part );

                    patient.apply_damage( ( &char_self ), bp, ccb::sim::random::range( char_self.world(),  25, 50 ),
                                          true );
                    ccb::domains::character::roll_critical_bionics_failure( char_self,  bp );

                    if( u_see ) {
                        patient.add_msg_player_or_npc( m_bad, _( "Your %s is severely damaged." ),
                                                       _( "<npcname>'s %s is severely damaged." ),
                                                       body_part_name_accusative( bp ) );
                    }
                }
            }
            break;
    }
}

bool ccb::domains::character::can_uninstall_bionic( const Character &char_self,  const bionic &bio, Character &installer, bool autodoc,
                                      int skill_level )
{

    // if malfunctioning bionics doesn't have associated item it gets a difficulty of 12
    int difficulty = 12;
    if( item::type_is_defined( bio.id->itype() ) ) {
        const itype *type = item::find_type( bio.id->itype() );
        if( type->bionic ) {
            difficulty = type->bionic->difficulty;
        }
    }

    const Character &player_character =
        ( char_self.world() != nullptr && char_self.world()->primary_character() != nullptr ) ?
        *char_self.world()->primary_character() : char_self;

    const auto notify_uninstall_popup = [&player_character]( const char *source,
    const std::string & msg ) {
        if( ccb::sim::prompts::notify_gameplay_popup( source, msg ) ) {
            ccb::sim::messages::push( player_character.world(),  m_info, "%s", msg );
        }
    };

    if( bio.is_included() ) {
        notify_uninstall_popup(
            "bionics::uninstall_parent",
            string_format( _( "%s must remove the parent bionic to remove the %s." ),
                           installer.disp_name(), bio.id->name ) );
        return false;
    }

    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        if( bid->required_bionic && bid->required_bionic == bio.id ) {
            notify_uninstall_popup(
                "bionics::uninstall_required",
                string_format( _( "%s cannot be removed because installed bionic %s requires it." ),
                               bio.id->name, bid->name ) );
            return false;
        }
    }

    if( bio.id->cant_remove_reason.has_value() ) {
        notify_uninstall_popup(
            "bionics::uninstall_cant_remove",
            string_format( bio.id->cant_remove_reason.value().translated(), char_self.disp_name( true ),
                           char_self.disp_name() ) );
        return false;
    }

    // warn a player that removing a limb removes CBMs that touch that limb
    std::vector<std::string> dependent_bionics;
    if( !bio.id->replaced_bodyparts.empty() ) {
        for( const bionic_id &installed : ccb::domains::character::get_bionics( char_self ) ) {
            if( installed == bio.id ) {
                continue;
            }
            for( const bodypart_str_id &bp : bio.id->replaced_bodyparts ) {
                if( installed->occupied_bodyparts.count( bp ) > 0 ) {
                    dependent_bionics.push_back( installed->name.translated() );
                    break;
                }
            }
        }
    }

    if( !dependent_bionics.empty() ) {
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                player_character, "bionics::uninstall_dependent",
                string_format( _( "Removing %s will also remove: %s" ), bio.id->name.translated(),
                               string_join( dependent_bionics, ", " ) ) ) ) {
            return false;
        }
    }

    // removal of bionics adds +2 difficulty over installation
    int chance_of_success = bionic_success_chance( autodoc, skill_level, difficulty + 2,
        installer );

    if( chance_of_success >= 100 ) {
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                player_character, "bionics::uninstall_confirm",
                _( "Are you sure you wish to uninstall the selected bionic?" ) ) ) {
            return false;
        }
    } else {
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                player_character, "bionics::uninstall_risk",
                string_format(
                    _( "WARNING: %i percent chance of SEVERE damage to all body parts!  Continue anyway?" ),
                    ( 100 - static_cast<int>( chance_of_success ) ) ) ) ) {
            return false;
        }
    }

    return true;
}

bool ccb::domains::character::uninstall_bionic( Character &char_self,  const bionic &bio, Character &installer, bool autodoc,
                                  int skill_level )
{
    const safe_reference<Creature> patient_reference = char_self.get_safe_reference();
    const safe_reference<Creature> installer_reference = installer.get_safe_reference();
    const bionic_uid target_uid = bio.get_uid();
    const bionic_id target_id = bio.id;
    std::vector<bodypart_id> occupied_body_parts;
    for( const auto &part : target_id->occupied_bodyparts ) {
        occupied_body_parts.push_back( part.first.id() );
    }

    // if malfunctioning bionics doesn't have associated item it gets a difficulty of 12
    int difficulty = 12;
    if( item::type_is_defined( target_id->itype() ) ) {
        const itype *type = item::find_type( target_id->itype() );
        if( type->bionic ) {
            difficulty = type->bionic->difficulty;
        }
    }

    // removal of bionics adds +2 difficulty over installation
    int pl_skill = ccb::domains::character::bionics_pl_skill( char_self,  autodoc, skill_level );
    int chance_of_success = bionic_success_chance( autodoc, skill_level, difficulty + 2, installer );

    // Surgery is imminent, retract claws or blade if active
    std::vector<bionic_uid> weapon_bionics_to_deactivate;
    for( const bionic &it : *installer.body_state().my_bionics ) {
        if( it.powered && it.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
            weapon_bionics_to_deactivate.push_back( it.get_uid() );
        }
    }
    for( const bionic_uid uid : weapon_bionics_to_deactivate ) {
        if( !installer_reference || !patient_reference ) {
            return false;
        }
        const std::optional<bionic *> installed =
            installer.find_bionic_by_uid( uid );
        if( installed && ( **installed ).powered &&
            ( **installed ).info().has_flag( json_flag_BIONIC_WEAPON ) ) {
            installer.deactivate_bionic( **installed );
        }
        if( !installer_reference || !patient_reference ) {
            return false;
        }
    }

    if( !patient_reference || !installer_reference ||
        !char_self.find_bionic_by_uid( target_uid ) ) {
        return false;
    }

    int success = chance_of_success - ccb::sim::random::range( char_self.world(),  1, 100 );
    if( installer.has_trait( trait_DEBUG_BIONICS ) ||
        installer.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
        const std::optional<bionic *> target =
            char_self.find_bionic_by_uid( target_uid );
        if( !target ) {
            return false;
        }
        ccb::domains::character::perform_uninstall( char_self, **target, difficulty, success, pl_skill );
        return static_cast<bool>( patient_reference );
    }
    char_self.assign_activity( bionic_operation_activity_actor(
                                       false, success, autodoc, pl_skill,
                                       difficulty, target_id, target_uid ) );
    if( !patient_reference ) {
        return false;
    }
    for( const bodypart_id &part : occupied_body_parts ) {
        char_self.add_effect(
            effect_under_operation, difficulty * 20_minutes,
            part, true, difficulty );
        if( !patient_reference ) {
            return false;
        }
    }

    return true;
}

namespace
{

void drop_uninstalled_cbm_item( const Character &char_self, const bionic_id &bio_id,
                                const std::optional<item> &source_item )
{
    item cbm = source_item ? *source_item : item( itype_burnt_out_bionic );
    if( !source_item && item::type_is_defined( bio_id->itype() ) ) {
        cbm = item( bio_id->itype() );
    }
    cbm.set_flag( flag_FILTHY );
    cbm.set_flag( flag_NO_STERILE );
    cbm.set_flag( flag_NO_PACKED );
    ccb::domains::items::set_fault( cbm, fault_bionic_salvaged, false, nullptr, true );
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        char_self.world()->current_map().add_item( char_self.pos_bub(), cbm );
    }
}

bool remove_dependent_bionics_on_uninstall( Character &char_self,
        const safe_reference<Creature> &character_reference, const bionic_id &bio_id )
{
    std::vector<bionic> dependent_bionics;
    for( const bionic &installed : *char_self.body_state().my_bionics ) {
        if( installed.id == bio_id ) {
            continue;
        }
        bool conflicts = false;
        for( const bodypart_str_id &bp : bio_id->replaced_bodyparts ) {
            if( installed.id->occupied_bodyparts.count( bp ) > 0 ) {
                conflicts = true;
                break;
            }
        }
        if( conflicts ) {
            dependent_bionics.push_back( installed );
        }
    }

    for( const bionic &dependent : dependent_bionics ) {
        if( !character_reference ) {
            return false;
        }
        const bionic_uid dependent_uid = dependent.get_uid();
        const bionic_id dependent_id = dependent.id;
        const std::optional<item> dependent_source_item = dependent.source_item;
        const auto dependent_mutations = dependent_id->give_mut_on_removal;
        if( !char_self.find_bionic_by_uid( dependent_uid ) ) {
            continue;
        }
        ccb::sim::messages::push( char_self.world(),  m_neutral, _( "%s removed with %s." ),
                 dependent_id->name.translated(), bio_id->name.translated() );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::removes_cbm>( char_self.getID(), dependent_id );
        }
        if( !character_reference ) {
            return false;
        }
        const std::optional<bionic *> current_dependent =
            char_self.find_bionic_by_uid( dependent_uid );
        if( !current_dependent ) {
            continue;
        }
        char_self.remove_bionic( **current_dependent );
        if( !character_reference ) {
            return false;
        }
        for( const trait_id &mid : dependent_mutations ) {
            if( !char_self.has_trait( mid ) ) {
                char_self.set_mutation( mid );
                if( !character_reference ) {
                    return false;
                }
            }
        }
        drop_uninstalled_cbm_item( char_self, dependent_id, dependent_source_item );
    }
    return true;
}

} // namespace

void ccb::domains::character::perform_uninstall( Character &char_self,  const bionic &bio, int difficulty, int success, int pl_skill )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    const bionic_id bio_id = bio.id;
    const std::optional<item> bio_source_item = bio.source_item;
    std::optional<bionic *> bio_opt = char_self.find_bionic_by_uid( bio_uid );
    if( !bio_opt ) {
        debugmsg( "Tried to uninstall non-existent bionic with UID %d", bio_uid );
        return;
    }

    if( success > 0 ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::removes_cbm>( char_self.getID(), bio_id );
        }
        if( !character_reference ) {
            return;
        }
        bio_opt = char_self.find_bionic_by_uid( bio_uid );
        if( !bio_opt ) {
            return;
        }

        char_self.add_msg_player_or_npc(
            m_neutral, _( "Your parts are jiggled back into their familiar places." ),
            _( "<npcname>'s parts are jiggled back into their familiar places." ) );
        ccb::sim::messages::push( char_self.world(),  m_good, _( "Successfully removed %s." ),
                                  bio_id.obj().name );
        char_self.remove_bionic( **bio_opt );
        if( !character_reference ) {
            return;
        }

        if( !remove_dependent_bionics_on_uninstall( char_self, character_reference, bio_id ) ) {
            return;
        }

        for( const trait_id &mid : bio_id->give_mut_on_removal ) {
            if( !character_reference ) {
                return;
            }
            if( !char_self.has_trait( mid ) ) {
                char_self.set_mutation( mid );
                if( !character_reference ) {
                    return;
                }
            }
        }

        if( !character_reference ) {
            return;
        }
        drop_uninstalled_cbm_item( char_self, bio_id, bio_source_item );
    } else {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::fails_to_remove_cbm>( char_self.getID(), bio_id );
        }
        if( !character_reference ) {
            return;
        }
        const float adjusted_skill = static_cast<float>( pl_skill ) - std::min( static_cast<float>( 40 ),
                                     static_cast<float>( pl_skill ) - static_cast<float>( pl_skill ) /
                                     static_cast<float>( 10.0 ) );
        ccb::domains::character::bionics_uninstall_failure( char_self, difficulty, success, adjusted_skill );
    }
    if( character_reference && char_self.world() != nullptr &&
        char_self.world()->active_map_context() != nullptr ) {
        map &here = char_self.world()->current_map();
        here.invalidate_map_cache( here.get_abs_sub().z() );
    }
}

bool ccb::domains::character::uninstall_bionic( Character &char_self,  const bionic &bio, monster &installer, Character &patient,
                                  float adjusted_skill )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return false;
    }
    map &here = char_self.world()->current_map();

    if( installer.ammo[itype_anesthetic] <= 0 ) {
        add_msg_if_player_sees( installer, _( "The %s's anesthesia kit looks empty." ), installer.name() );
        return false;
    }

    item bionic_to_uninstall = item( bio.info().itype(), calendar::turn_zero );
    const itype *itemtype = bionic_to_uninstall.type;
    int difficulty = itemtype->bionic->difficulty;
    int chance_of_success = ccb::internal::bionics_split::bionic_manip_cos(
                                char_self, adjusted_skill, difficulty + 2 );
    int success = chance_of_success - ccb::sim::random::range( char_self.world(),  1, 100 );

    const time_duration duration = difficulty * 20_minutes;
    // don't stack up the effect
    if( !installer.has_effect( effect_operating ) ) {
        installer.add_effect( effect_operating, duration + 5_turns );
    }

    patient.add_msg_if_player( m_bad,
                               _( "You feel a tiny pricking sensation in your right arm, and lose all sensation before abruptly blacking out." ) );
    if( patient.world() == nullptr || &patient != patient.world()->primary_character() ) {
        add_msg_if_player_sees( installer, m_bad,
                                _( "The %1$s gently inserts a syringe into %2$s's arm and starts injecting something while holding them down." ),
                                installer.name(), patient.disp_name() );
    }

    installer.ammo[itype_anesthetic] -= 1;

    patient.add_effect( effect_narcosis, duration );
    patient.add_effect( effect_sleep, duration );

    patient.add_msg_player_or_npc(
        _( "You fall asleep and %1$s starts operating." ),
        _( "<npcname> falls asleep and %1$s starts operating." ),
        installer.disp_name() );

    if( success > 0 ) {

        patient.add_msg_player_or_npc(
            m_neutral,
            _( "Your parts are jiggled back into their familiar places." ),
            _( "<npcname>'s parts are jiggled back into their familiar places." ) );
        patient.add_msg_player_or_npc(
            m_mixed,
            _( "Successfully removed %s." ),
            _( "Successfully removed %s." ),
            bio.info().name );

        const std::optional<item> bio_source_item = bio.source_item;
        const itype_id bio_itype = bio.info().itype();
        patient.remove_bionic( bio );
        if( bio_source_item ) {
            item cbm = *bio_source_item;
            cbm.set_flag( flag_FILTHY );
            cbm.set_flag( flag_NO_STERILE );
            cbm.set_flag( flag_NO_PACKED );
            ccb::domains::items::set_fault( cbm,  fault_bionic_salvaged, false, nullptr, true );
            here.add_item( patient.pos_bub(), cbm );
        } else {
            item cbm( itype_burnt_out_bionic );
            if( item::type_is_defined( bio_itype ) ) {
                cbm = bionic_to_uninstall;
            }
            cbm.set_flag( flag_FILTHY );
            cbm.set_flag( flag_NO_STERILE );
            cbm.set_flag( flag_NO_PACKED );
            ccb::domains::items::set_fault( cbm,  fault_bionic_salvaged, false, nullptr, true );
            here.add_item( patient.pos_bub(), cbm );
        }
    } else {
        ccb::domains::character::bionics_uninstall_failure( char_self,  installer, patient, difficulty, success, adjusted_skill );
    }

    return false;
}

