#include "bionics.h"
#include "character.h"

#include <optional>

#include "activity_actor_definitions.h"
#include "coordinates.h"
#include "effect.h"
#include "enums.h"
#include "avatar.h"
#include "flag.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "magic.h"
#include "map.h"
#include "messages.h"
#include "mp_inventory_activity.h"
#include "player_activity.h"
#include "player_control.h"
#include "sim/world/world_runtime.h"
#include "translations.h"
#include "type_id.h"

static const efftype_id effect_stunned( "stunned" );
static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );
static const quality_id qual_CUT( "CUT" );

// returns true if the spell was assigned
bool Character::cast_spell( spell &sp, bool fake_spell,
                            const std::optional<tripoint_bub_ms> &target )
{
    std::optional<tripoint_abs_ms> abs_target;
    if( target ) {
        const map &here = ( world() != nullptr &&
                            world()->active_map_context() != nullptr ) ? world()->current_map() :
                          g->runtime().current_map();
        abs_target = here.get_abs( *target );
    }
    if( !fake_spell && this == &( world() != nullptr ? world()->u() : g->runtime().u() ) ) {
        const auto handled = cata_mp::client_cast_spell( sp.id(), abs_target );
        if( handled ) {
            return *handled;
        }
    }

    if( is_armed() && !sp.no_hands() && !has_flag( json_flag_SUBTLE_SPELL ) &&
        !get_wielded_item()->has_flag( flag_MAGIC_FOCUS ) && !sp.check_if_component_in_hand( *this ) ) {
        ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You need your hands free to cast this spell!" ) );
        return false;
    }

    if( !sp.valid_caster_condition( *this ) ) {
        ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                                  sp.failed_caster_condition_message() );
        return false;
    }

    if( !progression_.magic->has_enough_energy( *this, sp ) ) {
        ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You don't have enough %s to cast the spell." ),
                 sp.energy_string() );
        return false;
    }

    if( !sp.no_hands() && !has_flag( json_flag_SUBTLE_SPELL ) &&
        has_effect( effect_stunned ) ) {
        ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You can't focus enough to cast spell." ) );
        return false;
    }

    if( sp.energy_source() == magic_energy_type::hp && !has_quality( qual_CUT ) ) {
        ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You cannot cast Blood Magic without a cutting implement." ) );
        return false;
    }

    // The spell menu disables powers that cannot currently be cast, but other
    // entry points (notably recasting the last spell) bypass that menu.
    if( sp.has_components() ) {
        invalidate_crafting_inventory();
    }
    if( !sp.can_cast( *this ) ) {
        if( !sp.has_required_components( *this ) ) {
            ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                     _( "You don't have the components to cast %s." ), sp.name() );
        } else {
            ccb::sim::messages::push( world(),  game_message_params{ m_bad, gmf_bypass_cooldown },
                     _( "You cannot cast %s right now." ), sp.name() );
        }
        return false;
    }

    std::optional<int> fake_spell_level;
    if( fake_spell ) {
        fake_spell_level = sp.get_level();
    }

    assign_activity( spellcasting_activity_actor(
                         time_duration::from_moves<int>( sp.casting_time( *this ) ),
                         sp.id(), abs_target, fake_spell_level ) );
    return true;
}

bool bionic::activate_spell( Character &caster ) const
{
    const bool controlled = caster.world() != nullptr && caster.world()->controls() != nullptr ?
                            caster.world()->controls()->controlled( caster ) :
                            caster.has_native_player_control();
    if( ( !controlled &&
          caster.mind().activity.execution() != activity_execution::authoritative ) ||
        !id->spell_on_activate ) {
        // the return value tells us if the spell fails. if it has no spell it can't fail
        return true;
    }
    spell sp = id->spell_on_activate->get_spell( caster );
    return caster.cast_spell( sp, true, std::nullopt );
}
