#include "combat_internal.h"

#include <algorithm>
#include <string>

#include "domains/character/character.h"
#include "domains/combat/ranged.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/messages.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "item.h"

namespace ccb::internal::combat_split
{
namespace
{
const flag_id json_flag_BOLT_ACTION( "BOLT_ACTION" );
const flag_id json_flag_LEVER_ACTION( "LEVER_ACTION" );
const flag_id json_flag_PUMP_ACTION( "PUMP_ACTION" );

std::string resolve_bolt_cycle_sound( const item &gun )
{
    const islot_gun &g = *gun.type->gun;
    if( g.bolt_cycle_sound.empty() ) {
        return {};
    }
    if( g.bolt_cycle_sound != "bolt_cycle" ) {
        return g.bolt_cycle_sound;
    }
    if( gun.has_flag( json_flag_BOLT_ACTION ) ) {
        return "bolt_cycle";
    }
    if( gun.has_flag( json_flag_PUMP_ACTION ) ) {
        return "pump_cycle";
    }
    if( gun.has_flag( json_flag_LEVER_ACTION ) ) {
        return "lever_cycle";
    }
    return "charge_handle";
}

void emit_bolt_cycle_sound( Character &char_self, map &here, const item &gun,
                            const std::string &sfx_variant )
{
    const islot_gun &g = *gun.type->gun;
    const tripoint_bub_ms pos = char_self.pos_bub( here );
    const int vol = g.bolt_cycle_noise_volume;
    if( vol > 0 ) {
        sounds::sound( here.world(), pos, vol, sounds::sound_t::movement,
                       g.bolt_cycle_noise.translated() );
    }
    if( here.is_reality_bubble() && !sfx_variant.empty() &&
        sfx::has_exact_variant_sound( here.world(), "fire_gun", sfx_variant ) ) {
        sfx::play_variant_sound( here.world(), "fire_gun", sfx_variant,
                                 sfx::get_heard_volume( here.world(), pos ),
                                 sfx::get_heard_angle( here.world(), pos ) );
    }
}
} // namespace

bool handle_manual_bolt_or_chamber( Character &char_self, map &here, item &gun )
{
    if( !ccb::domains::items::supports_chamber( gun ) ) {
        return false;
    }
    if( ccb::domains::items::has_spent_chamber_casing( gun ) ) {
        const itype_id spent = ccb::domains::items::spent_chamber_ammo_id( gun );
        ccb::domains::items::set_spent_chamber_casing( gun, itype_id::NULL_ID() );
        if( !spent.is_null() ) {
            cycle_action( gun, spent, &here, char_self.pos_bub( here ) );
        }
        const int moves = ccb::domains::items::bolt_cycle_moves( char_self, gun );
        char_self.mod_moves( -moves );
        emit_bolt_cycle_sound( char_self, here, gun, resolve_bolt_cycle_sound( gun ) );
        const bool is_pump = gun.has_flag( json_flag_PUMP_ACTION );
        const bool is_lever = gun.has_flag( json_flag_LEVER_ACTION );
        if( ccb::domains::items::feed_chamber_from_magazine( gun, &here, char_self.pos_bub( here ),
                &char_self ) ) {
            char_self.add_msg_player_or_npc(
                m_info,
                is_pump ? _( "You pump your %s, ejecting the spent casing and chambering a round." ) :
                is_lever ? _( "You work the lever of your %s, ejecting the spent casing and chambering a round." ) :
                _( "You cycle the bolt of your %s, ejecting the spent casing and chambering a round." ),
                is_pump ? _( "<npcname> pumps their %s." ) :
                is_lever ? _( "<npcname> works the lever of their %s." ) :
                _( "<npcname> cycles the bolt of their %s." ),
                gun.tname() );
        } else {
            char_self.add_msg_player_or_npc(
                m_info,
                is_pump ? _( "You pump your %s, ejecting the spent casing." ) :
                is_lever ? _( "You work the lever of your %s, ejecting the spent casing." ) :
                _( "You cycle the bolt of your %s, ejecting the spent casing." ),
                is_pump ? _( "<npcname> pumps their %s." ) :
                is_lever ? _( "<npcname> works the lever of their %s." ) :
                _( "<npcname> cycles the bolt of their %s." ),
                gun.tname() );
        }
        char_self.body_state().recoil = std::min(
                                            MAX_RECOIL,
                                            char_self.body_state().recoil + get_action_penalty( here, char_self, gun ) );
        char_self.mark_aim_cache_dirty();
        return true;
    }
    if( ccb::domains::items::has_chamber_round( gun ) ) {
        return false;
    }
    const bool was_locked_open = ccb::domains::items::is_bolt_locked_open( gun );
    if( !ccb::domains::items::feed_chamber_from_magazine( gun, &here, char_self.pos_bub( here ),
            &char_self ) ) {
        return false;
    }
    const int base_moves = ccb::domains::items::bolt_cycle_moves( char_self, gun );
    const int moves = was_locked_open ? std::max( 10, base_moves / 3 ) : base_moves;
    char_self.mod_moves( -moves );
    emit_bolt_cycle_sound( char_self, here, gun,
                           was_locked_open ? gun.type->gun->bolt_release_sound :
                           resolve_bolt_cycle_sound( gun ) );
    if( was_locked_open ) {
        char_self.add_msg_player_or_npc(
            m_info,
            _( "You release the bolt of your %s, chambering a round." ),
            _( "<npcname> releases the bolt of their %s." ),
            gun.tname() );
    } else {
        char_self.add_msg_player_or_npc(
            m_info,
            _( "You chamber a round in your %s." ),
            _( "<npcname> chambers a round in their %s." ),
            gun.tname() );
    }
    char_self.body_state().recoil = std::min(
                                        MAX_RECOIL,
                                        char_self.body_state().recoil + get_action_penalty( here, char_self, gun ) );
    char_self.mark_aim_cache_dirty();
    return true;
}

bool manual_release_or_cycle_bolt( Character &char_self, map &here, item &gun )
{
    if( !gun.is_gun() || gun.is_gunmod() ) {
        return false;
    }
    if( ccb::domains::items::is_bolt_locked_open( gun ) ) {
        const bool fed = ccb::domains::items::feed_chamber_from_magazine(
                             gun, &here, char_self.pos_bub( here ), &char_self );
        if( !fed ) {
            ccb::domains::items::set_bolt_locked_open( gun, false );
        }
        const int moves = std::max( 10, ccb::domains::items::bolt_cycle_moves( char_self, gun ) / 3 );
        char_self.mod_moves( -moves );
        emit_bolt_cycle_sound( char_self, here, gun, gun.type->gun->bolt_release_sound );
        if( fed ) {
            char_self.add_msg_player_or_npc(
                m_info,
                _( "You release the bolt of your %s, chambering a round." ),
                _( "<npcname> releases the bolt of their %s." ),
                gun.tname() );
        } else {
            char_self.add_msg_player_or_npc(
                m_info,
                _( "You release the bolt of your %s." ),
                _( "<npcname> releases the bolt of their %s." ),
                gun.tname() );
        }
        char_self.body_state().recoil = std::min(
                                            MAX_RECOIL,
                                            char_self.body_state().recoil +
                                            get_action_penalty( here, char_self, gun ) );
        char_self.mark_aim_cache_dirty();
        return true;
    }
    if( handle_manual_bolt_or_chamber( char_self, here, gun ) ) {
        return true;
    }
    if( !ccb::domains::items::supports_chamber( gun ) ) {
        char_self.add_msg_if_player( m_info,
                                     _( "Your %s has no bolt catch or chamber to release." ),
                                     gun.tname() );
    } else if( ccb::domains::items::has_chamber_round( gun ) ) {
        char_self.add_msg_if_player( m_info,
                                     _( "Your %s already has a round chambered." ),
                                     gun.tname() );
    } else {
        char_self.add_msg_if_player( m_info,
                                     _( "The bolt on your %s is already closed." ),
                                     gun.tname() );
    }
    return false;
}

} // namespace ccb::internal::combat_split
