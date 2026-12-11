#include "domains/creatures/mondefense.h"

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/combat/ballistics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/creatures/mattack_actors.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/viewer.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map *resolve_defense_map( const monster &m, const Creature *source )
{
    ccb::sim::WorldRuntime *const m_wr = m.world();
    if( m_wr != nullptr && m_wr->active_map_context() != nullptr ) {
        return &m_wr->current_map();
    }
    ccb::sim::WorldRuntime *const s_wr = source != nullptr ? source->world() : nullptr;
    if( s_wr != nullptr && s_wr->active_map_context() != nullptr ) {
        return &s_wr->current_map();
    }
    return nullptr;
}
} // namespace

static const ammo_effect_str_id ammo_effect_DRAW_AS_LINE( "DRAW_AS_LINE" );
static const ammo_effect_str_id ammo_effect_NO_DAMAGE_SCALING( "NO_DAMAGE_SCALING" );

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_electric( "electric" );

static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

void mdefense::none( monster &, Creature *, const dealt_projectile_attack * )
{
}

bool Character::avoids_electric_melee_shock() const
{
    // Players/NPCs can avoid the shock if they wear non-conductive gear on their hands
    if( !inventory_state().worn.hands_conductive() ) {
        return true;
    }
    // Players/NPCs can avoid the shock by using non-conductive weapons
    if( get_wielded_item() && !ccb::domains::items::conductive( *get_wielded_item() ) ) {
        if( body_state().reach_attacking ) {
            return true;
        }
        if( used_weapon() ) {
            return true;
        }
    }
    return false;
}

void mdefense::zapback( monster &m, Creature *const source,
                        dealt_projectile_attack const *proj )
{
    map *const here_ptr = resolve_defense_map( m, source );
    if( here_ptr == nullptr ) {
        return;
    }
    map &here = *here_ptr;

    if( source == nullptr ) {
        return;
    }
    // If we have a projectile, we're a ranged attack, no zapback.
    if( proj != nullptr ) {
        return;
    }

    if( source->avoids_electric_melee_shock() ) {
        return;
    }

    if( source->is_elec_immune() ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = m.world();
    if( wr != nullptr && wr->player_view() != nullptr &&
        wr->player_view()->sees( here, source->pos_bub( here ) ) ) {
        ccb::sim::WorldRuntime *const rt = source->world();
        const game_message_type msg_type = ( rt != nullptr && rt->primary_avatar() != nullptr &&
                                             source == &rt->u() ) ?
                                           m_bad : m_info;
        ccb::sim::messages::push( rt, msg_type,
                                  _( "Striking the %1$s shocks %2$s!" ),
                                  m.name(), source->disp_name() );
    }

    const damage_instance shock {
        damage_electric, static_cast<float>( ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1, 5 ) )
    };
    source->deal_damage( &m, bodypart_id( "arm_l" ), shock );
    source->deal_damage( &m, bodypart_id( "arm_r" ), shock );

    source->check_dead_state( &here );
}

void mdefense::acidsplash( monster &m, Creature *const source,
                           dealt_projectile_attack const *const proj )
{
    map *const here_ptr = resolve_defense_map( m, source );
    if( here_ptr == nullptr ) {
        return;
    }
    map &here = *here_ptr;

    if( source == nullptr ) {
        return;
    }
    size_t num_drops = ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  4,
                       6 );
    // Would be useful to have the attack data here, for cutting vs. bashing etc.
    if( proj ) {
        // Projectile didn't penetrate the target, no acid will splash out of it.
        if( proj->dealt_dam.total_damage() <= 0 ) {
            return;
        }
        // Less likely for a projectile to deliver enough force
        if( !ccb::sim::random::chance( ( source != nullptr ? source->world() : nullptr ),  3 ) ) {
            return;
        }
    } else {
        if( const Character *const foe = dynamic_cast<Character *>( source ) ) {
            const item_location weapon = foe->get_wielded_item();
            if( weapon && ccb::domains::items::has_edged_damage( *(weapon) ) ) {
                num_drops += ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  3, 4 );
            }
            if( foe->unarmed_attack() ) {
                const damage_instance acid_burn{
                    damage_acid, static_cast<float>( ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1, 5 ) )
                };
                source->deal_damage( &m, ccb::sim::random::chance( ( source != nullptr ? source->world() :
                                     nullptr ),  2 ) ? bodypart_id( "hand_l" ) : bodypart_id( "hand_r" ),
                                     acid_burn );
                source->add_msg_if_player( m_bad, _( "Acid covering %s burns your hand!" ), m.disp_name() );
            }
        }
    }

    // Don't splatter directly on the `m`, that doesn't work well
    std::vector<tripoint_bub_ms> pts = closest_points_first( source->pos_bub( here ), 1 );
    pts.erase( std::remove( pts.begin(), pts.end(), m.pos_bub( here ) ), pts.end() );

    projectile prj;
    prj.speed = 10;
    prj.range = 4;
    prj.proj_effects.insert( ammo_effect_DRAW_AS_LINE );
    prj.proj_effects.insert( ammo_effect_NO_DAMAGE_SCALING );
    prj.impact.add_damage( damage_acid,
                           ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1, 3 ) );
    dealt_projectile_attack atk;
    for( size_t i = 0; i < num_drops; i++ ) {
        const tripoint_bub_ms &target = random_entry( ( source != nullptr ? source->world() : nullptr ),
                                        pts );
        projectile_attack( atk, prj, &here, m.pos_bub( here ), target, dispersion_sources{ 1200 }, &m );
    }

    ccb::sim::WorldRuntime *const wr = m.world();
    if( wr != nullptr && wr->player_view() != nullptr &&
        wr->player_view()->sees( here, m.pos_bub( here ) ) ) {
        ccb::sim::messages::push( source->world(), m_warning,
                                  _( "Acid sprays out of %s as it is hit!" ), m.disp_name() );
    }
}

void mdefense::return_fire( monster &m, Creature *source, const dealt_projectile_attack *proj )
{
    const map *const here_ptr = resolve_defense_map( m, source );
    if( here_ptr == nullptr ) {
        return;
    }
    const map &here = *here_ptr;

    // No return fire for untargeted projectiles, i.e. from explosions.
    if( source == nullptr ) {
        return;
    }
    // No return fire for melee attacks.
    if( proj == nullptr ) {
        return;
    }
    // No return fire from dead monsters.
    if( m.is_dead_state() ) {
        return;
    }

    const Character *const foe = dynamic_cast<Character *>( source );
    // No return fire for quiet or completely silent projectiles (bows, throwing etc).
    if( foe == nullptr || !foe->get_wielded_item() ||
        ccb::domains::items::gun_noise( *(foe->get_wielded_item()) ).volume < rl_dist( m.pos_bub( here ),
                source->pos_bub( here ) ) ) {
        return;
    }

    const tripoint_bub_ms fire_point = source->pos_bub( here );
    // If target actually was not damaged by projectile - then do not bother
    // Also it covers potential exploit - peek throwing potentially can be used to exhaust turret ammo
    if( proj != nullptr && proj->dealt_dam.total_damage() == 0 ) {
        return;
    }

    // No return fire if attacker is seen
    if( m.sees( here, *source ) ) {
        return;
    }

    const int distance_to_source = rl_dist( m.pos_bub( here ), source->pos_bub( here ) );

    // TODO: implement different rule, dependent on sound and probably some other things
    // Add some inaccuracy since it is blind fire (at a tile, not the player directly)
    const int dispersion = 150;

    for( const std::pair<const std::string, mtype_special_attack> &attack : m.type->special_attacks ) {
        if( attack.second->id == "gun" &&
            attack.second->try_return_fire( m, fire_point, distance_to_source, dispersion ) ) {
            // We only return fire once with one gun.
            return;
        }
    }
}
