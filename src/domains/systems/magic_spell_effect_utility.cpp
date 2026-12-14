#include <set>
#include <string>

#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/character.h"
#include "domains/character/morale_types.h"
#include "domains/character/player_control.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/systems/debug.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/systems/magic_spell_effect_split_internal.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"

void spell_effect::map( const spell &sp, Creature &caster, const tripoint_bub_ms & )
{
    if( !( caster.world() != nullptr && caster.world()->controls() != nullptr &&
           caster.world()->controls()->controlled( caster ) ) ) {
        return;
    }
    const tripoint_abs_omt center = caster.pos_abs_omt();
    if( caster.world()->overmaps() != nullptr ) {
        caster.world()->overmaps()->reveal( center.xy(), sp.aoe( caster ), center.z() );
    }
}

void spell_effect::morale( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area =
        ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    if( sp.effect_data().empty() ) {
        debugmsg( "ERROR: %s must have a valid morale_type as effect_str.  None specified.",
                  sp.id().c_str() );
        return;
    }
    if( !morale_type( sp.effect_data() ).is_valid() ) {
        debugmsg( "ERROR: %s must have a valid morale_type as effect_str.  %s is invalid.",
                  sp.id().c_str(), sp.effect_data() );
        return;
    }
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        Character *player_target;
        if( !( sp.is_valid_target( caster, potential_target ) &&
               ( player_target = creatures.creature_at<Character>( potential_target ) ) ) ) {
            continue;
        }
        player_target->add_morale( morale_type( sp.effect_data() ), sp.damage( caster ), 0,
                                   sp.duration_turns( caster ),
                                   sp.duration_turns( caster ) / 10, false );
        sp.make_sound( potential_target, caster );
    }
}

void spell_effect::revive( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area =
        ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const species_id spec( sp.effect_data() );
    for( const tripoint_bub_ms &aoe : area ) {
        for( item &corpse : here.i_at( aoe ) ) {
            const mtype *mt = ccb::domains::items::get_mtype( corpse );
            if( !( corpse.is_corpse() && ccb::domains::items::can_revive( corpse ) && corpse.active &&
                   mt->has_flag( mon_flag_REVIVES ) && !mt->has_flag( mon_flag_DORMANT ) &&
                   mt->in_species( spec ) && !mt->has_flag( mon_flag_NO_NECRO ) ) ) {
                continue;
            }
            if( here.world() != nullptr &&
                ccb::domains::game::revive_corpse( *here.world(), aoe, corpse ) ) {
                here.i_rem( aoe, &corpse );
                break;
            }
        }
    }
}

void spell_effect::revive_dormant( const spell &sp, Creature &caster,
                                   const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area =
        ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const species_id spec( sp.effect_data() );
    for( const tripoint_bub_ms &aoe : area ) {
        for( item &corpse : here.i_at( aoe ) ) {
            const mtype *mt = ccb::domains::items::get_mtype( corpse );
            if( !( corpse.is_corpse() && ccb::domains::items::can_revive( corpse ) && corpse.active &&
                   mt->has_flag( mon_flag_REVIVES ) && mt->has_flag( mon_flag_DORMANT ) &&
                   mt->in_species( spec ) ) ) {
                continue;
            }
            if( here.world() != nullptr &&
                ccb::domains::game::revive_corpse( *here.world(), aoe, corpse, 3 ) ) {
                here.i_rem( aoe, &corpse );
                break;
            }
        }
    }
}

void spell_effect::remove_effect( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area =
        ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &aoe : area ) {
        if( Creature *critter = creatures.creature_at( aoe ) ) {
            critter->remove_effect( efftype_id( sp.effect_data() ) );
        }
    }
}

void spell_effect::emit( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area =
        ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    for( const tripoint_bub_ms &aoe : area ) {
        ccb::internal::magic_spell_effect_split::target_map( &caster ).emit_field(
            aoe, emit_id( sp.effect_data() ) );
    }
}
