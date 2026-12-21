#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
namespace
{
map &target_map( const Creature *who )
{
    cata_assert( who != nullptr && who->world() != nullptr &&
                 who->world()->active_map_context() != nullptr );
    return who->world()->current_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_absorbed_acidic( "absorbed_acidic" );
static const efftype_id effect_absorbed_electric( "absorbed_electric" );
static const efftype_id effect_absorbed_pupating( "absorbed_pupating" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grown_of_fuse( "grown_of_fuse" );
static const efftype_id effect_monster_locked_on( "monster_locked_on" );
static const mtype_id mon_amalgamation_breather( "mon_amalgamation_breather" );
static const mtype_id mon_amalgamation_breather_hub( "mon_amalgamation_breather_hub" );
static const mtype_id mon_breather( "mon_breather" );
static const mtype_id mon_breather_hub( "mon_breather_hub" );
static const mtype_id mon_hound_tindalos_afterimage( "mon_hound_tindalos_afterimage" );
static const mtype_id mon_zombie_gasbag_crawler( "mon_zombie_gasbag_crawler" );
static const mtype_id mon_zombie_gasbag_impaler( "mon_zombie_gasbag_impaler" );

bool mattack::upgrade( monster *z )
{
    const map &here = target_map( z );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr && rt->player_view() != nullptr );

    std::vector<monster *> targets;
    for( monster &zed : rt->creatures()->all_monsters() ) {
        // Check this first because it is a relatively cheap check
        if( zed.can_upgrade() ) {
            // Then do the more expensive ones
            if( z->attitude_to( zed ) != Creature::Attitude::HOSTILE &&
                ccb::internal::mon_split::within_target_range( z, &zed, 10 ) ) {
                targets.push_back( &zed );
            }
        }
    }
    if( targets.empty() ) {
        // Nobody to upgrade, get MAD!
        z->anger = 100;
        return false;
    } else {
        // We've got zombies to upgrade now, calm down again
        z->anger = 5;
    }

    // Takes one turn
    z->mod_moves( -z->type->speed );

    monster *target = random_entry( rt, targets );

    std::string old_name = target->name();
    viewer &player_view = *rt->player_view();
    const bool could_see = player_view.sees( here, *target );
    target->hasten_upgrade();
    target->try_upgrade( false );
    const bool can_see = player_view.sees( here, *target );
    if( player_view.sees( here, *z ) ) {
        if( could_see ) {
            ccb::sim::messages::push( rt, m_warning,
                                      //~ %1$s is the name of the zombie upgrading the other, %2$s is the zombie being upgraded.
                                      _( "You feel a sudden, intense burst of energy in the air between the %1$s and the %2$s." ),
                                      z->name(), old_name );
        } else {
            ccb::sim::messages::push( rt, m_warning,
                                      _( "You feel a sudden, intense burst of energy from the %s." ), z->name() );
        }
    }
    if( target->name() != old_name ) {
        if( could_see && can_see ) {
            //~ %1$s is the pre-upgrade monster, %2$s is the post-upgrade monster.
            ccb::sim::messages::push( rt, m_warning,
                                      _( "The %1$s becomes a %2$s!" ), old_name,
                                      target->name() );
        } else if( could_see ) {
            ccb::sim::messages::push( rt, m_warning,
                                      _( "The %s vanishes!" ), old_name );
        } else if( can_see ) {
            ccb::sim::messages::push( rt, m_warning,
                                      _( "A %s appears!" ), target->name() );
        }
    }

    return true;
}

bool mattack::breathe( monster *z )
{
    // It takes a while
    z->mod_moves( -to_moves<int>( 1_seconds ) );
    bool old_breather_type = z->type->id == mon_breather || z->type->id == mon_breather_hub;
    mtype_id breather_type = old_breather_type ? mon_breather : mon_amalgamation_breather;
    mtype_id hub_type = old_breather_type ? mon_breather_hub : mon_amalgamation_breather_hub;
    int spawn_radius = old_breather_type ? 3 : 2;

    bool able = z->type->id == hub_type;
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    if( !able ) {
        for( const tripoint_bub_ms &dest : target_map( z ).points_in_radius( z->pos_bub(),
                spawn_radius ) ) {
            monster *const mon = creatures.creature_at<monster>( dest );
            if( mon && mon->type->id == hub_type ) {
                able = true;
                break;
            }
        }
    }
    if( !able ) {
        return true;
    }

    if( monster *const spawned = ccb::domains::game::place_critter_around( *rt, breather_type,
                                 z->pos_bub(), 1 ) ) {
        spawned->reset_special( "BREATHE" );
        ccb::domains::creatures::make_ally( *spawned,  *z );
    }

    return true;
}

bool mattack::brandish( monster *z )
{
    const map &here = target_map( z );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );

    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }
    // Only brandish if we can see you!
    if( !z->sees( here, rt->player() ) ) {
        return false;
    }
    ccb::sim::messages::push( here.world(),  m_warning, _( "He's brandishing a knife!" ) );
    ccb::sim::messages::push( here.world(),  _( "Quiet, quiet" ) );

    return true;
}

bool mattack::flesh_golem( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    int dist = rl_dist( z->pos_abs(), target->pos_abs() );
    if( dist > 20 ||
        !z->sees( here, *target ) ) {
        return false;
    }

    if( dist > 1 ) {
        if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  12 ) ) {
            z->mod_moves( -to_moves<int>( 2_seconds ) );
            // It doesn't "nearly deafen you" when it roars from the other side of bubble
            sounds::sound( here.world(), z->pos_bub( here ), 80, sounds::sound_t::alert,
                           _( "a terrifying roar!" ), false, "shout", "roar" );
            return true;
        }
        return false;
    }
    if( !z->is_adjacent( target, true ) ) {
        // No attacking through floor, even if we can see the target somehow
        return false;
    }
    add_msg_if_player_sees( *z, _( "The %1$s swings a massive claw at %2$s!" ),
                            z->name(), target->disp_name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_bash,
                               ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  5, 10 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = target->deal_damage( z, hit, dam_inst ).total_damage();
    if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  6 ) ) {
        target->add_effect( effect_downed, 3_minutes );
    }

    //~ 1$s is bodypart name, 2$d is damage value.
    target->add_msg_if_player( m_bad, _( "Your %1$s is battered for %2$d damage!" ),
                               body_part_name( hit ), dam );
    target->on_hit( &here, z, hit,  z->type->melee_skill );

    return true;
}

bool mattack::tindalos_teleport( monster *z )
{
    map &here = target_map( z );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr );

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }
    if( ccb::sim::random::chance( rt, 7 ) ) {
        if( monster *const afterimage = ccb::domains::game::place_critter_around( *rt,
                                         mon_hound_tindalos_afterimage,
                                         z->pos_bub( here ),
                                         1 ) ) {
            z->mod_moves( -to_moves<int>( 1_seconds ) * 1.4 );
            ccb::domains::creatures::make_ally( *afterimage,  *z );
            afterimage->nickname = z->nickname;
            add_msg_if_player_sees( *z, m_warning,
                                    _( "The hound's movements chaotically rewind as a living afterimage splits from it!" ) );
        }
    }
    const int distance_to_target = rl_dist( z->pos_abs(), target->pos_abs() );
    if( distance_to_target > 5 ) {
        const tripoint_bub_ms oldpos = z->pos_bub( here );
        const bool locked_on = z->has_effect( effect_monster_locked_on );
        for( const tripoint_bub_ms &dest : here.points_in_radius( target->pos_bub( here ), 4 ) ) {
            // Only teleports if player has been seen and locked on
            if( !locked_on ) {
                continue;
            }
            if( ccb::domains::maps::is_cornerfloor( here,  dest ) ) {
                if( ccb::domains::game::is_empty( *rt, dest ) ) {
                    z->setpos( here, dest );
                    // Not teleporting if it means losing sight of our current target
                    if( z->sees( here, *target ) ) {
                        here.add_field( oldpos, fd_tindalos_rift, 2 );
                        here.add_field( dest, fd_tindalos_rift, 2 );
                        add_msg_if_player_sees( *z, m_bad,
                                                _( "The %s dissipates and reforms itself from the angles in the corner." ), z->name() );
                        return true;
                    }
                }
            }
        }
        // couldn't teleport without losing sight of target
        z->setpos( here, oldpos );
        return true;
    }
    return true;
}

bool mattack::flesh_tendril( monster *z )
{
    map &here = target_map( z );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr );

    Creature *target = z->attack_target();

    if( target == nullptr || !z->sees( here, *target ) ) {
        if( ccb::sim::random::chance( rt, 70 ) ) {
            ccb::sim::messages::push( rt, _( "The floor trembles underneath your feet." ) );
            z->mod_moves( -to_moves<int>( 2_seconds ) );
            sounds::sound( rt, z->pos_bub(), MAX_VIEW_DISTANCE, sounds::sound_t::alert,
                           _( "a deafening roar!" ), false, "shout", "roar" );
        }
        return false;
    }

    const int distance_to_target = rl_dist( z->pos_abs(), target->pos_abs() );

    // the monster summons stuff to fight you
    if( distance_to_target > 3 &&
        ccb::sim::random::chance( rt, 12 ) ) {
        mtype_id spawned = mon_zombie_gasbag_crawler;
        if( ccb::sim::random::chance( rt, 2 ) ) {
            spawned = mon_zombie_gasbag_impaler;
        }
        if( monster *const summoned = ccb::domains::game::place_critter_around( *rt, spawned,
                                      z->pos_bub(), 1 ) ) {
            z->mod_moves( -to_moves<int>( 1_seconds ) );
            ccb::domains::creatures::make_ally( *summoned,  *z );
            ccb::domains::maps::propagate_field( here,  z->pos_bub( here ), fd_gibs_flesh, 75, 1 );
            add_msg_if_player_sees( *z, m_warning, _( "A %s struggles to pull itself free from the %s!" ),
                                    summoned->name(), z->name() );
        }
        return true;
    }

    if( ( distance_to_target == 2 || distance_to_target == 3 ) &&
        ccb::sim::random::chance( rt, 4 ) ) {
        //it pulls you towards itself and then knocks you away
        bool pulled = z->type->special_attacks.at( "ranged_pull" )->call( *z );
        if( pulled && ccb::sim::random::chance( rt, 4 ) ) {
            sounds::sound( rt, z->pos_bub(), MAX_VIEW_DISTANCE, sounds::sound_t::alarm,
                           _( "a deafening roar!" ), false, "shout", "roar" );
        }
        return pulled;
    }

    if( distance_to_target <= 1 ) {
        if( ccb::sim::random::chance( rt, 8 ) ) {
            ccb::domains::game::fling_creature( *rt, target,
                                                coord_to_angle( z->pos_bub(), target->pos_bub() ),
                                                z->type->melee_sides * z->type->melee_dice * 3 );
        } else {
            z->type->special_attacks.at( "grab" )->call( *z );
        }
    }

    return false;
}

bool mattack::zombie_fuse( monster *z )
{
    map &here = target_map( z );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr && rt->missions() != nullptr );

    monster *critter = nullptr;
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        critter = creatures.creature_at<monster>( p );
        if( critter != nullptr && critter->faction == z->faction
            && critter != z && critter->get_size() <= z->get_size() ) {
            break;
        }
        critter = nullptr;
    }

    if( critter == nullptr || ( z->has_effect( effect_grown_of_fuse ) &&
                                ( z->get_hp() + critter->get_hp() > z->get_hp_max() + z->get_effect(
                                      effect_grown_of_fuse ).get_max_intensity() ) ) ) {
        return false;
    }
    add_msg_if_player_sees( *z, _( "The %1$s fuses with the %2$s." ),
                            critter->name(), z->name() );
    z->mod_moves( -to_moves<int>( 2_seconds ) );
    int hp_or_vlm = std::min( critter->get_hp_max(), ( 80 * ( critter->get_volume() / 62500_ml ) ) );
    const int existing_intensity = z->has_effect( effect_grown_of_fuse ) ?
                                   z->get_effect( effect_grown_of_fuse ).get_intensity() :
                                   0;
    const int new_intensity = hp_or_vlm + existing_intensity;
    add_msg_debug( debugmode::DF_MATTACK,
                   "%s adding %d total grown_of_fuse intensity from %d hp/volume and %d existing intensity",
                   z->name(),
                   new_intensity,
                   hp_or_vlm,
                   existing_intensity );

    if( z->get_size() < creature_size::huge ) {
        z->add_effect( effect_grown_of_fuse, 10_days, true, new_intensity );
    }
    if( critter->has_flag( mon_flag_ELECTRIC ) ) {
        z->add_effect( effect_absorbed_electric, 60_days, true );
    } else if( critter->has_flag( mon_flag_ACIDTRAIL ) || critter->has_flag( mon_flag_ACID_BLOOD ) ) {
        z->add_effect( effect_absorbed_acidic, 60_days, true );
        // Use SMALLSLUDGETRAIL because pupating zombies have that in common
    } else if( critter->has_flag( mon_flag_SMALLSLUDGETRAIL ) ) {
        z->add_effect( effect_absorbed_pupating, 60_days, true );
    }

    z->heal( critter->get_hp(), true );
    if( rt->missions()->on_creature_fusion( *z, *critter ) ) {
        z->mission_fused.emplace_back( critter->name() );
        z->mission_fused.insert( z->mission_fused.end(),
                                 critter->mission_fused.begin(), critter->mission_fused.end() );
        // let the player know that they still need to kill the fusing monster
        add_msg_if_player_sees( *z, _( "%1$s still seems to be moving inside %2$s…" ),
                                critter->name(), z->name() );
    }
    critter->death_drops = false;
    critter->quiet_death = true;
    critter->die( &here, z );
    return true;
}
