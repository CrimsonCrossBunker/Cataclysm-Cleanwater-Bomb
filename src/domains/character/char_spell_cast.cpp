#include "domains/character/bionics.h"
#include "domains/character/character.h"

#include <optional>

#include "activities/actor_defs_study_loot.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic.h"
#include "domains/map/map_query_ops.h"
#include "domains/systems/messages.h"
#include "sim/world/world_session_hooks.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

static const efftype_id effect_stunned( "stunned" );
static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );
static const quality_id qual_CUT( "CUT" );

// returns true if the spell was assigned
bool Character::cast_spell( spell &sp, bool fake_spell,
                            const std::optional<tripoint_bub_ms> &target )
{
    std::optional<tripoint_abs_ms> abs_target;
    std::optional<ccb::protocol::world_coord> abs_coord;
    if( target ) {
        const map &here = active_map();
        abs_target = ccb::domains::maps::get_abs( here, *target );
        abs_coord = ccb::protocol::world_coord{ abs_target->x(), abs_target->y(), abs_target->z() };
    }
    if( ccb::sim::WorldRuntime *const wr = world();
        !fake_spell && wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->primary_character() == this ) {
        const auto handled = wr->mp_hooks()->client_cast_spell( *wr, sp.id().str(), abs_coord );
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
        fake_spell_level = sp.get_level( world() );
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
