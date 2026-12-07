#include "domains/character/bionic_activation.h"
#include "domains/character/martial_style_selection.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

#include <utility>

#include "domains/systems/calendar.h"

#include "domains/game/action.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_water_activity.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/rng.h"
#include "domains/systems/units.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "activities/player_activity.h"
#include "sim/world/world_runtime.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/map/map_fields_scent_ops.h"

bool bionic_requires_adjacent_target( const bionic_id &id )
{
    return id == bionic_id( "bio_lockpick" ) || id == bionic_id( "bio_lighter" ) ||
           id == bionic_id( "bio_emp" );
}

bool supports_owned_bionic_action( const bionic &bio, bionic_action action )
{
    if( action == bionic_action::deactivate ) {
        return true;
    }
    if( ( !bio.info().activated && !bio.info().activate_remove_cbm ) ||
        bio.info().has_flag( json_character_flag( "BIONIC_GUN" ) ) ) {
        return false;
    }
    return true;
}

bool valid_bionic_activation_choices( Character &who, const bionic &bio,
                                      const bionic_activation_choices &choices )
{
    if( bio.id == bionic_id( "bio_remote" ) ) {
        if( choices.target || choices.martial_style || choices.water_corpse || choices.weapon ||
            choices.unwield ) {
            return false;
        }
        return choices.remote_vehicle ? !choices.radio &&
               valid_bionic_remote_vehicle_access( who, bio.get_uid(), *choices.remote_vehicle ) :
               choices.radio && *choices.radio >= 0 && *choices.radio <= 3 && who.get_power_level() >= 1_kJ;
    }
    if( choices.remote_vehicle || choices.radio ) {
        return false;
    }

    if( bio.info().has_flag( json_character_flag( "BIONIC_WEAPON" ) ) ) {
        if( choices.target || choices.martial_style || choices.water_corpse ) {
            return false;
        }
        item_location held = who.get_wielded_item();
        if( !held || ( held->has_flag( flag_NO_UNWIELD ) && ccb::domains::character::is_using_bionic_weapon( who ) ) ) {
            return choices.weapon == 0 && !choices.unwield;
        }
        return !held->has_flag( flag_NO_UNWIELD ) && choices.unwield &&
               held->uid().get_value() == choices.weapon &&
               valid_item_disposition( who, held, *choices.unwield );
    }
    if( choices.weapon != 0 || choices.unwield ) {
        return false;
    }
    if( bio.id == bionic_id( "bio_water_extractor" ) ) {
        return !choices.target && !choices.martial_style && choices.water_corpse &&
               resolve_bionic_water_source( who, *choices.water_corpse );
    }
    if( choices.water_corpse ) {
        return false;
    }
    if( bio.id == bionic_id( "bio_cqb" ) ) {
        return !choices.target && choices.martial_style &&
               valid_martial_style_choice( who, *choices.martial_style, bio.get_uid() );
    }
    if( choices.martial_style ) {
        return false;
    }
    if( !bionic_requires_adjacent_target( bio.id ) ) {
        return !choices.target;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( !choices.target ||
        !here.inbounds( *choices.target ) || choices.target->z() != who.pos_abs().z() ||
        rl_dist( who.pos_abs(), *choices.target ) > 1 ) {
        return false;
    }
    const tripoint_bub_ms target = here.get_bub( *choices.target );
    if( bio.id == bionic_id( "bio_lockpick" ) ) {
        return valid_adjacent_tool_target( adjacent_tool_action::lockpick, who, here,
                                           null_item_reference(), *choices.target );
    }
    return bio.id != bionic_id( "bio_lighter" ) ||
           ( ccb::domains::maps::is_flammable( here,  target ) && !here.get_field( target, fd_fire ) );
}

std::optional<bionic_activation_choices> query_bionic_activation_choices(
    Character &who, const bionic &bio )
{
    if( bio.id == bionic_id( "bio_remote" ) ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
        const std::vector<ccb::protocol::ChoiceOption> opts = {
            { "0", _( "Control vehicle" ), true },
            { "1", _( "RC radio" ), true }
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    who.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "bionic_activation::bio_remote", _( "Perform which function:" ), opts, true ) );
        if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            *ans->selected_index > 1 ) {
            return std::nullopt;
        }
        const int function = *ans->selected_index;
        bionic_activation_choices result;
        item controller( itype_id( function == 0 ? "remotevehcontrol" : "radiocontrol" ),
                         calendar::turn_zero );
        controller.charges = units::to_kilojoule( who.get_power_level() );
        if( function == 0 ) {
            item_activation_choices choice;
            if( !query_remote_vehicle_choices( who, controller, choice ) ) {
                return std::nullopt;
            }
            result.remote_vehicle = std::move( choice );
        } else {
            const int choice = iuse::query_radiocontrol( &who, controller );
            if( choice < 0 ) {
                return std::nullopt;
            }
            result.radio = choice;
        }
        return result;
    }

    if( bio.info().has_flag( json_character_flag( "BIONIC_WEAPON" ) ) ) {
        bionic_activation_choices result;
        item_location held = who.get_wielded_item();
        if( held && !held->has_flag( flag_NO_UNWIELD ) ) {
            result.weapon = held->uid().get_value();
            result.unwield = query_item_disposition( who, held,
                             string_format( _( "Stop wielding %s?" ), held->tname() ) );
            if( !result.unwield ) {
                return std::nullopt;
            }
        }
        return result;
    }
    if( bio.id == bionic_id( "bio_water_extractor" ) ) {
        bionic_activation_choices result;
        result.water_corpse = query_bionic_water_source( who );
        return result.water_corpse ? std::make_optional( result ) : std::nullopt;
    }
    if( bio.id == bionic_id( "bio_cqb" ) ) {
        bionic_activation_choices result;
        bool cancelled = false;
        const std::optional<martial_style_choice> picked =
            query_martial_style_choice_session( who, bio.get_uid(), &cancelled );
        if( !picked.has_value() && !cancelled &&
            ccb::sim::active_choice_session( who.world() ) != nullptr &&
            ccb::sim::active_choice_session( who.world() )->has_pending_choice() ) {
            return std::nullopt;
        }
        result.martial_style = picked.has_value()
                               ? *picked
                               : martial_style_choice{ martial_style_action::cancel, matype_id() };
        return result;
    }
    if( !bionic_requires_adjacent_target( bio.id ) ) {
        return bionic_activation_choices{};
    }
    const bionic_id type = bio.id;
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    std::optional<tripoint_abs_ms> target;
    if( type == bionic_id( "bio_lockpick" ) ) {
        target = query_adjacent_tool_target( adjacent_tool_action::lockpick, who, here,
                                             null_item_reference() );
    } else {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::target_coord(
                        type == bionic_id( "bio_lighter" ) ? "bionic_activation::bio_lighter" :
                        "bionic_activation::bio_emp",
                        type == bionic_id( "bio_lighter" ) ? _( "Start a fire where?" ) :
                        _( "Create an EMP where?" ),
                        {}, true ) );
        if( ans != nullptr && !ans->cancelled && ans->confirmed && ans->target_coord.has_value() ) {
            target = tripoint_abs_ms( ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
        }
    }
    return target ? std::make_optional( bionic_activation_choices{ target } ) : std::nullopt;
}

bool execute_owned_bionic_action( Character &who, unsigned int uid,
                                  const bionic_id &expected_type,
                                  const bionic_activation_choices &choices, bionic_action action )
{
    const character_action_guard lifetime( who );
    const auto bio = who.find_bionic_by_uid( uid );
    if( !lifetime || who.mind().activity || who.get_moves() <= 0 || !bio ||
        ( *bio )->id != expected_type || !supports_owned_bionic_action( **bio, action ) ||
        ( action == bionic_action::activate ? !valid_bionic_activation_choices( who, **bio, choices ) :
          ( choices.target.has_value() || choices.martial_style.has_value() ||
            choices.water_corpse.has_value() || choices.weapon != 0 || choices.unwield.has_value() ||
            choices.remote_vehicle.has_value() || choices.radio.has_value() ) ) ) {
        return false;
    }
    const activity_execution previous = who.mind().activity.execution();
    who.mind().activity.set_execution( activity_execution::authoritative );
    const on_out_of_scope restore_role( [&]() {
        if( lifetime ) {
            who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative : previous );
        }
    } );
    return action == bionic_action::activate ? who.activate_bionic( **bio, false, nullptr,
            ( bionic_requires_adjacent_target( ( *bio )->id ) ||
              choices.martial_style || choices.water_corpse || choices.remote_vehicle || choices.radio ||
              ( *bio )->info().has_flag( json_character_flag( "BIONIC_WEAPON" ) ) ) ? &choices : nullptr ) :
           who.deactivate_bionic( **bio );
}

bool execute_bionic_remote_choices( Character &who, unsigned int uid,
                                    const bionic_activation_choices &choices )
{
    if( choices.remote_vehicle ) {
        return begin_bionic_remote_vehicle_access( who, uid, *choices.remote_vehicle );
    }
    if( !choices.radio ) {
        return false;
    }
    const character_action_guard lifetime( who );
    item controller( itype_id( "radiocontrol" ), calendar::turn_zero );
    controller.charges = units::to_kilojoule( who.get_power_level() );
    controller.set_flag( flag_USES_BIONIC_POWER );
    const auto result = iuse::radiocontrol_action( &who, &controller, *choices.radio );
    if( !lifetime ) {
        return false;
    }
    const auto bio = who.find_bionic_by_uid( uid );
    if( !bio || ( *bio )->id != bionic_id( "bio_remote" ) ) {
        return false;
    }
    if( result && *result > 0 ) {
        ccb::domains::character::mod_power_level( who,  -1_kJ );
    }
    ( *bio )->powered = controller.active;
    return result.has_value();
}
