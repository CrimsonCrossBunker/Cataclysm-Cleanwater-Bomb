#include "domains/map/map_pathfinding_ops.h"
// CTLG #26/#58 by fairyarmadillo (worm-girl), adapted under CC-BY-SA-3.0.
#include "domains/movement/grappling.h"

#include <algorithm>
#include <cmath>
#include "domains/character/character.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/flag.h"
#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/npc/npc.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::grappling
{
static const efftype_id effect_grappled( "grappled" );
static const efftype_id effect_grappling( "grappling" );

bool holding( const Character &who )
{
    return who.has_effect( effect_grappling );
}

Creature *held_creature( Character &who )
{
    if( !holding( who ) || !who.world() || !who.world()->creatures() ) {
        return nullptr;
    }
    for( Creature &other : who.world()->creatures()->all_creatures() ) {
        for( const effect &eff : other.get_effects_with_flag( flag_id( "GRAB" ) ) ) {
            if( eff.get_id() == effect_grappled &&
                eff.get_source().get_character_id() == who.getID() ) {
                return &other;
            }
        }
    }
    return nullptr;
}

Character *holder( Creature &victim )
{
    for( const effect &eff : victim.get_effects_with_flag( flag_id( "GRAB" ) ) ) {
        if( eff.get_id() != effect_grappled ) {
            continue;
        }
        Creature *source = eff.get_source().resolve_creature( victim.world() );
        Character *who = source ? source->as_character() : nullptr;
        if( who && !who->is_dead_state() && held_creature( *who ) == &victim &&
            rl_dist( who->pos_abs(), victim.pos_abs() ) == 1 ) {
            return who;
        }
    }
    return nullptr;
}

void release( Character &who )
{
    if( Creature *victim = held_creature( who ) ) {
        // A character grapple has its own ID; never erase a monster's other grabs.
        victim->remove_effect( effect_grappled );
    }
    who.remove_effect( effect_grappling );
}

void maintain( Character &who )
{
    if( !holding( who ) ) {
        return;
    }
    Creature *victim = held_creature( who );
    if( !victim || victim->is_dead_state() || who.is_dead_state() ||
        rl_dist( who.pos_abs(), victim->pos_abs() ) != 1 ||
        !ccb::domains::maps::valid_move( who.active_map(), who.pos_bub(), victim->pos_bub(),
                                         false, false ) ||
        who.has_effect( efftype_id( "incorporeal" ) ) ||
        victim->has_effect( efftype_id( "incorporeal" ) ) || who.is_armed() ||
        who.is_mounted() ||
        ccb::domains::character::get_working_arm_count( who ) < 1 || who.get_stamina() < 300 ) {
        release( who );
        return;
    }
    ccb::domains::character::set_activity_level( who, EXPLOSIVE_EXERCISE );
    ccb::domains::character::burn_energy_arms( who, -300 );
}

bool escape( Creature &victim, bool attacking )
{
    if( !victim.has_effect( effect_grappled ) ) {
        return true;
    }
    Character *who = holder( victim );
    if( !who || victim.has_effect( efftype_id( "incorporeal" ) ) ) {
        victim.remove_effect( effect_grappled );
        return true;
    }
    if( attacking ) {
        return true;
    }
    if( const npc *ally = victim.as_npc(); ally && ally->is_player_ally() ) {
        return false;
    }
    const effect &eff = victim.get_effect( effect_grappled );
    if( calendar::now( victim.world() ) - eff.get_start_time() <=
        time_duration::from_turns( std::max( 1, 1 + 100 / std::max( 1, victim.get_speed() ) ) ) ) {
        return false;
    }
    float power = 10;
    if( const Character *ch = victim.as_character() ) {
        power = ch->get_str() + ch->get_skill_level( skill_id( "unarmed" ) ) * 2;
    } else if( const monster *mon = victim.as_monster() ) {
        power = mon->type->melee_skill + mon->type->melee_damage.total_damage();
    }
    if( !ccb::sim::random::ratio( victim.world(), power, eff.get_intensity() ) ) {
        return false;
    }
    who->add_msg_if_player( m_warning, _( "%s breaks free from your grab!" ), victim.disp_name() );
    release( *who );
    return true;
}

bool prepare_drag( Character &who, map &here, const tripoint_bub_ms &destination )
{
    Creature *victim = held_creature( who );
    if( !victim ) {
        return true;
    }
    if( destination.z() != who.pos_bub().z() || destination == victim->pos_bub() ||
        !ccb::domains::maps::passable( here, who.pos_bub() ) ||
        !ccb::domains::maps::valid_move( here, victim->pos_bub(), who.pos_bub(), false, false ) ) {
        return false;
    }
    const double load = units::to_kilogram( victim->get_weight() ) /
                        std::max( 1, who.get_str() * static_cast<int>( who.get_size() ) );
    const int odds = static_cast<int>( std::clamp( load * load, 1.0, 1000.0 ) );
    if( ccb::sim::random::chance( who.world(), odds ) ) {
        return true;
    }
    who.add_msg_if_player( m_bad, _( "You strain to drag %s." ), victim->disp_name() );
    return false;
}

void finish_drag( Character &who, map &here, const tripoint_abs_ms &previous )
{
    Creature *victim = held_creature( who );
    if( victim && who.pos_abs() != previous && here.inbounds( previous ) &&
        !who.world()->creatures()->creature_at( previous ) ) {
        victim->setpos( here, here.get_bub( previous ) );
        ccb::domains::maps::creature_on_trap( here, *victim );
    }
}
} // namespace ccb::domains::grappling
