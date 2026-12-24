#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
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

static const ammo_effect_str_id ammo_effect_APPLY_SAP( "APPLY_SAP" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_fungus( "fungus" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const itype_id itype_sporeos( "sporeos" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const mtype_id mon_biollante( "mon_biollante" );
static const mtype_id mon_creeper_hub( "mon_creeper_hub" );
static const mtype_id mon_creeper_vine( "mon_creeper_vine" );
static const mtype_id mon_fungal_wall( "mon_fungal_wall" );
static const mtype_id mon_fungaloid( "mon_fungaloid" );
static const mtype_id mon_fungaloid_young( "mon_fungaloid_young" );
static const mtype_id mon_leech_blossom( "mon_leech_blossom" );
static const mtype_id mon_leech_root_drone( "mon_leech_root_drone" );
static const mtype_id mon_leech_root_runner( "mon_leech_root_runner" );
static const mtype_id mon_leech_stalk( "mon_leech_stalk" );
static const mtype_id mon_triffid( "mon_triffid" );
static const species_id species_LEECH_PLANT( "LEECH_PLANT" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
static const ter_str_id ter_t_root_wall( "t_root_wall" );
static const ter_str_id ter_t_tree( "t_tree" );
static const ter_str_id ter_t_tree_young( "t_tree_young" );
static const ter_str_id ter_t_underbrush( "t_underbrush" );
static const trait_id trait_MARLOSS( "MARLOSS" );
static const trait_id trait_MARLOSS_BLUE( "MARLOSS_BLUE" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

bool mattack::growplants( monster *z )
{
    map &here = target_map( z );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 3 ) ) {

        // Only affect natural, dirtlike terrain or trees.
        if( !( here.has_flag_ter( ter_furn_flag::TFLAG_DIGGABLE, p ) ||
               here.has_flag_ter( ter_furn_flag::TFLAG_TREE, p ) ||
               here.ter( p ) == ter_t_tree_young ) ) {
            continue;
        }

        if( ccb::domains::maps::is_bashable( here,  p ) && ccb::sim::random::chance( here.world(),  3 ) ) {
            // Destroy everything
            ccb::domains::maps::destroy( here,  p );
            // And then make the ground fertile
            here.ter_set( p, ter_t_dirtmound );
            continue;
        }

        // 1 in 4 chance to grow a tree
        if( !ccb::sim::random::chance( here.world(),  4 ) ) {
            if( ccb::sim::random::chance( here.world(),  3 ) ) {
                // If no tree, perhaps underbrush
                here.ter_set( p, ter_t_underbrush );
            }

            continue;
        }

        // Grow a tree and pierce stuff with it
        Creature *critter = creatures.creature_at( p );
        // Don't grow under friends (and self)
        if( critter != nullptr &&
            z->attitude_to( *critter ) == Creature::Attitude::FRIENDLY ) {
            continue;
        }

        here.ter_set( p, ter_t_tree_young );
        if( critter == nullptr || critter->uncanny_dodge() ) {
            continue;
        }

        const bodypart_id &hit = ccb::internal::mon_split::body_part_hit_by_plant( z->world() );
        critter->add_msg_player_or_npc( m_bad,
                                        //~ %s is bodypart name in accusative.
                                        _( "A tree bursts forth from the earth and pierces your %s!" ),
                                        //~ %s is bodypart name in accusative.
                                        _( "A tree bursts forth from the earth and pierces <npcname>'s %s!" ),
                                        body_part_name_accusative( hit ) );
        critter->deal_damage( z, hit, damage_instance( damage_stab, ccb::sim::random::range( here.world(),
                              10, 30 ) ) );
    }

    // 1 in 5 chance of making existing vegetation grow larger
    if( !ccb::sim::random::chance( here.world(),  5 ) ) {
        return true;
    }
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 5 ) ) {
        const ter_id &ter = here.ter( p );
        if( ter != ter_t_tree_young && ter != ter_t_underbrush ) {
            // Skip as soon as possible to avoid all the checks
            continue;
        }

        Creature *critter = creatures.creature_at( p );
        if( critter != nullptr && z->attitude_to( *critter ) == Creature::Attitude::FRIENDLY ) {
            // Don't buff terrain below friends (and self)
            continue;
        }

        if( ter == ter_t_tree_young ) {
            // Young tree => tree
            // TODO: Make this deal damage too - young tree can be walked on, tree can't
            here.ter_set( p, ter_t_tree );
        } else if( ter == ter_t_underbrush ) {
            // Underbrush => young tree
            here.ter_set( p, ter_t_tree_young );
            if( critter != nullptr && !critter->uncanny_dodge() ) {
                const bodypart_id &hit = ccb::internal::mon_split::body_part_hit_by_plant( z->world() );
                critter->add_msg_player_or_npc( m_bad,
                                                //~ %s is bodypart name in accusative.
                                                _( "The underbrush beneath your feet grows and pierces your %s!" ),
                                                //~ %s is bodypart name in accusative.
                                                _( "Underbrush grows into a tree, and it pierces <npcname>'s %s!" ),
                                                body_part_name_accusative( hit ) );
                critter->deal_damage( z, hit, damage_instance( damage_stab, ccb::sim::random::range( here.world(),
                                      10, 30 ) ) );
            }
        }
    }

    // added during refactor, previously had no cooldown reset
    return true;
}

bool mattack::grow_vine( monster *z )
{
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    if( z->friendly ) {
        if( rl_dist( rt->player().pos_bub(), z->pos_bub() ) <= 3 ) {
            // Friendly vines keep the area around you free, so you can move.
            return false;
        }
    }
    z->mod_moves( -to_moves<int>( 1_seconds ) );
    // Attempt to fill up to 8 surrounding tiles.
    for( int i = 0; i < ccb::sim::random::range( rt, 1, 8 );
         ++i ) {
        if( monster *const vine = ccb::domains::game::place_critter_around( *rt, mon_creeper_vine,
                                  z->pos_bub(), 1 ) ) {
            ccb::domains::creatures::make_ally( *vine,  *z );
            // Store position of parent hub in vine goal point.
            vine->set_dest( z->pos_abs() );
        }
    }

    return true;
}

// Return true if the creeper hub that spawned the vine is still there
static bool has_vine_parent( monster *z )
{
    if( !z->has_dest() || !target_map( z ).inbounds( z->get_dest() ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const monster *parent = rt->creatures()->creature_at<monster>( z->get_dest() );
    return parent != nullptr && parent->type->id == mon_creeper_hub;
}

bool mattack::vine( monster *z )
{
    if( !has_vine_parent( z ) ) {
        // TODO: Should probably die instead.
        return true;
    }
    int vine_neighbors = 0;
    map &here = target_map( z );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    z->mod_moves( -to_moves<int>( 1_seconds ) );
    for( const tripoint_bub_ms &dest : here.points_in_radius( z->pos_bub(), 1 ) ) {
        Creature *critter = creatures.creature_at( dest );
        if( critter != nullptr && z->attitude_to( *critter ) == Creature::Attitude::HOSTILE ) {
            if( critter->uncanny_dodge() ) {
                return true;
            }

            const bodypart_id &bphit = critter->get_random_body_part();
            critter->add_msg_player_or_npc( m_bad,
                                            //~ 1$s monster name(vine), 2$s bodypart in accusative
                                            _( "The %1$s lashes your %2$s!" ),
                                            _( "The %1$s lashes <npcname>'s %2$s!" ),
                                            z->name(),
                                            body_part_name_accusative( bphit ) );
            damage_instance d;
            d.add_damage( damage_cut, 8 );
            d.add_damage( damage_bash, 8 );
            critter->deal_damage( z, bphit, d );
            critter->check_dead_state( &here );
            z->mod_moves( -to_moves<int>( 1_seconds ) );
            return true;
        }

        if( monster *const neighbor = creatures.creature_at<monster>( dest ) ) {
            if( neighbor->type->id == mon_creeper_vine ) {
                vine_neighbors++;
            }
        }
    }
    // Calculate distance from nearest hub
    int dist_from_hub = rl_dist( z->pos_abs(), z->get_dest() );
    if( dist_from_hub > 20 || vine_neighbors > 5 ||
        ccb::sim::random::chance( here.world(),  7 - vine_neighbors ) ||
        !ccb::sim::random::chance( here.world(),  dist_from_hub ) ) {
        return true;
    }
    if( monster *const vine = ccb::domains::game::place_critter_around( *rt, mon_creeper_vine,
                              z->pos_bub(), 1 ) ) {
        ccb::domains::creatures::make_ally( *vine,  *z );
        vine->reset_special( "VINE" );
        // Store position of parent hub in vine goal point.
        vine->set_dest( z->get_dest() );
    }

    return true;
}

bool mattack::spit_sap( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ||
        rl_dist( z->pos_abs(), target->pos_abs() ) > 12 ||
        !z->sees( here, *target ) ) {
        return false;
    }

    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    projectile proj;
    proj.speed = 10;
    proj.range = 12;
    proj.proj_effects.insert( ammo_effect_APPLY_SAP );
    proj.impact.add_damage( damage_acid,
                            ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  5, 10 ) );
    dealt_projectile_attack atk;
    projectile_attack( atk, proj, &here, z->pos_bub(), target->pos_bub(), dispersion_sources{ 150 },
                       z );

    return true;
}

bool mattack::triffid_heartbeat( monster *z )
{
    sounds::sound( z->world(), z->pos_bub(), 14, sounds::sound_t::movement, _( "thu-THUMP." ),
                   true, "misc", "heartbeat" );
    z->mod_moves( -to_moves<int>( 3_seconds ) );
    if( z->friendly != 0 ) {
        return true;
        // TODO: when friendly: open a way to the stairs, don't spawn monsters
    }
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    if( player_character.posz() != z->posz() ) {
        // Maybe remove this and allow spawning monsters above?
        return true;
    }

    map &here = target_map( z );
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    const tripoint_bub_ms z_pos = z->pos_bub( here );

    creature_tracker &creatures = *rt->creatures();
    static pathfinding_settings root_pathfind( {{damage_bash, 10}}, 20, 50, 0, false, false, false,
    false, false, false );
    const pathfinding_target pf_t = pathfinding_target::point( z_pos );
    if( rl_dist( z_pos, pos ) > 5 &&
        !ccb::domains::maps::route( here,  pos, pf_t, root_pathfind ).empty() ) {
        ccb::sim::messages::push( player_character.world(),  m_warning,
                                  _( "The root walls creak around you." ) );
        for( const tripoint_bub_ms &dest : here.points_in_radius( z_pos, 3 ) ) {
            if( ccb::domains::game::is_empty( *rt, dest ) &&
                ccb::sim::random::chance( player_character.world(),  4 ) ) {
                here.ter_set( dest, ter_t_root_wall );
            } else if( here.ter( dest ) == ter_t_root_wall &&
                       ccb::sim::random::chance( player_character.world(),  10 ) ) {
                here.ter_set( dest, ter_t_dirt );
            }
        }
        // Open blank tiles as long as there's no possible route
        int tries = 0;
        while( ccb::domains::maps::route( here,  pos, pf_t, root_pathfind ).empty() &&
               tries < 20 ) {
            point_bub_ms p( ccb::sim::random::range( player_character.world(),  pos.x(), z_pos.x() - 3 ),
                            ccb::sim::random::range( player_character.world(),  pos.y(), z_pos.y() - 3 ) );
            tripoint_bub_ms dest( p, z->posz() );
            tries++;
            here.ter_set( dest, ter_t_dirt );
            if( rl_dist( dest, pos ) > 3 && creatures.num_creatures() < 30 &&
                !creatures.creature_at( dest ) &&
                ccb::sim::random::chance( player_character.world(),  20 ) ) { // Spawn an extra monster
                mtype_id montype = mon_triffid;
                if( ccb::sim::random::chance( player_character.world(),  4 ) ) {
                    montype = mon_creeper_hub;
                } else if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
                    montype = mon_biollante;
                }
                if( monster *const plant = ccb::domains::game::place_critter_at( *rt, montype, dest ) ) {
                    ccb::domains::creatures::make_ally( *plant,  *z );
                }
            }
        }

    } else { // The player is close enough for a fight!

        // Spawn a monster in (about) every second surrounding tile.
        for( int i = 0; i < 4; ++i ) {
            if( monster *const triffid = ccb::domains::game::place_critter_around( *rt, mon_triffid, z_pos,
                                         1 ) ) {
                ccb::domains::creatures::make_ally( *triffid,  *z );
            }
        }
    }

    return true;
}

bool mattack::fungus( monster *z )
{
    // TODO: Infect NPCs?
    // It takes a while
    z->mod_moves( -to_moves<int>( 2_seconds ) );

    //~ the sound of a fungus releasing spores
    sounds::sound( z->world(), z->pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ), false,
                   "misc", "puff" );
    add_msg_if_player_sees( *z, m_warning, _( "Spores are released from the %s!" ), z->name() );

    // Use less laggy methods of reproduction when there is a lot of mons around
    double spore_chance = 0.25;
    int radius = 1;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const int creature_count = rt->creatures()->num_creatures();
    if( creature_count > 25 ) {
        // Number of creatures in the bubble and the resulting average number of spores per "Pouf!":
        // 0-25: 2
        // 50  : 0.5
        // 75  : 0.22
        // 100 : 0.125
        // Assuming all creatures in the bubble were fungaloids (unlikely), the average number of spores per generation:
        // 25  : 50
        // 50  : 25
        // 75  : 17
        // 100 : 13
        spore_chance *= ( 25.0 / creature_count ) * ( 25.0 / creature_count );
        if( ccb::sim::random::ratio( rt, creature_count, 100 ) ) {
            // Don't make the increased radius spawn more spores
            const double old_area = ( ( 2 * radius + 1 ) * ( 2 * radius + 1 ) ) - 1;
            radius++;
            const double new_area = ( ( 2 * radius + 1 ) * ( 2 * radius + 1 ) ) - 1;
            spore_chance *= old_area / new_area;
        }
    }

    map &here = target_map( z );
    fungal_effects fe;
    for( const tripoint_bub_ms &sporep : here.points_in_radius( z->pos_bub(), radius ) ) {
        if( sporep == z->pos_bub() ) {
            continue;
        }
        const int dist = rl_dist( z->pos_bub(), sporep );
        if( !ccb::sim::random::chance( here.world(),  dist ) ||
            here.impassable( sporep ) ||
            ( dist > 1 && !here.clear_path( z->pos_bub(), sporep, 2, 1, 10 ) ) ) {
            continue;
        }

        fe.fungalize( here, sporep, z, spore_chance );
    }

    return true;
}

bool mattack::fungus_corporate( monster *z )
{
    map &here = target_map( z );

    if( ccb::sim::random::ratio( here.world(),  1, 20 ) ) {
        sounds::sound( here.world(), z->pos_bub(), 10, sounds::sound_t::speech,
                       _( "\"Buy SpOreos™ now!\"" ) );
        const ccb::sim::WorldRuntime *const rt = z->world();
        cata_assert( rt != nullptr && rt->player_view() != nullptr );
        const viewer &player_view = *rt->player_view();
        if( player_view.sees( here, *z ) ) {
            ccb::sim::messages::push( here.world(),  m_warning,
                                      _( "Delicious snacks are released from the %s!" ), z->name() );
            here.add_item( z->pos_bub(), item( itype_sporeos ) );
        } // only spawns SpOreos if the player is near; can't have the COMMONERS stealing our product from good customers
        return true;
    } else {
        return fungus( z );
    }
}

bool mattack::fungus_haze( monster *z )
{
    //~ That spore sound again
    sounds::sound( z->world(), z->pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ), true,
                   "misc", "puff" );
    add_msg_if_player_sees( *z, m_info, _( "The %s pulses, and fresh fungal material bursts forth!" ),
                            z->name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
    map &here = target_map( z );
    for( const tripoint_bub_ms &dest : here.points_in_radius( z->pos_bub(), 3 ) ) {
        here.add_field( dest, fd_fungal_haze, ccb::sim::random::range( here.world(),  1, 2 ) );
    }

    return true;
}

bool mattack::fungus_big_blossom( monster *z )
{
    map &here = target_map( z );

    bool firealarm = false;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    const bool u_see = player_view.sees( here, *z );
    // Fungal fire-suppressor! >:D
    for( const tripoint_bub_ms &dest : here.points_in_radius( z->pos_bub(), 6 ) ) {
        if( here.get_field_intensity( dest, fd_fire ) != 0 ) {
            firealarm = true;
        }
        if( firealarm ) {
            here.remove_field( dest, fd_fire );
            here.remove_field( dest, fd_smoke );
            here.add_field( dest, fd_fungal_haze, 3 );
        }
    }
    // Special effects handled outside the loop
    if( firealarm ) {
        if( u_see ) {
            // Sucks up all the smoke
            ccb::sim::messages::push( here.world(),  m_warning, _( "The %s suddenly inhales!" ), z->name() );
        }
        //~Sound of a giant fungal blossom inhaling
        sounds::sound( here.world(), z->pos_bub(), 20, sounds::sound_t::combat, _( "WOOOSH!" ),
                       true, "misc", "inhale" );
        if( u_see ) {
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The %s discharges an immense flow of spores, smothering the flames!" ),
                                      z->name() );
        }
        //~Sound of a giant fungal blossom blowing out the dangerous fire!
        sounds::sound( here.world(), z->pos_bub(), 20, sounds::sound_t::combat, _( "POUFF!" ),
                       true, "misc", "exhale" );
        return true;
    } else {
        // No fire detected, routine haze-emission
        //~ That spore sound, much louder
        sounds::sound( here.world(), z->pos_bub(), 15, sounds::sound_t::combat, _( "POUF." ), true,
                       "misc", "puff" );
        if( u_see ) {
            ccb::sim::messages::push( here.world(),  m_info,
                                      _( "The %s pulses, and fresh fungal material bursts forth!" ), z->name() );
        }
        z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
        for( const tripoint_bub_ms &dest : here.points_in_radius( z->pos_bub(), 12 ) ) {
            here.add_field( dest, fd_fungal_haze, ccb::sim::random::range( here.world(),  1, 2 ) );
        }
    }

    return true;
}

bool mattack::fungus_inject( monster *z )
{
    map &here = target_map( z );
    // For faster copy+paste
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    Creature *target = &player_character;
    if( rl_dist( z->pos_bub(), player_character.pos_bub() ) > 1 ) {
        return false;
    }

    if( player_character.has_trait( trait_THRESH_MARLOSS ) ||
        player_character.has_trait( trait_THRESH_MYCUS ) ) {
        z->friendly = 1;
        return true;
    }
    if( player_character.has_trait( trait_MARLOSS ) &&
        player_character.has_trait( trait_MARLOSS_BLUE ) &&
        !player_character.crossed_threshold() ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "The %s seems to wave you toward the tower…" ), z->name() );
        z->anger = 0;
        return true;
    }
    if( z->friendly ) {
        // TODO: attack other creatures, not just player_character, for now just skip the code below as it
        // only attacks player_character but the monster is friendly.
        return true;
    }
    ccb::sim::messages::push( player_character.world(),  m_warning,
                              _( "The %s jabs at you with a needlelike point!" ), z->name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_cut,
                               ccb::sim::random::range( player_character.world(),  5, 11 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = player_character.deal_damage( z, hit, dam_inst ).total_damage();
    if( dam > 0 ) {
        //~ 1$s is monster name, 2$s bodypart in accusative
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "The %1$s sinks its point into your %2$s!" ), z->name(),
                                  body_part_name_accusative( hit ) );
        // do not fungal infect a bionic limb
        if( !hit->has_flag( json_flag_BIONIC_LIMB ) &&
            ccb::sim::random::chance( player_character.world(),  10 - dam ) ) {
            player_character.add_effect( effect_fungus, 10_minutes, true );
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "You feel thousands of live spores pumping into you…" ) );
        }
    } else {
        //~ 1$s is monster name, 2$s bodypart in accusative
        ccb::sim::messages::push( player_character.world(),
                                  _( "The %1$s strikes your %2$s, but your armor protects you." ), z->name(),
                                  body_part_name_accusative( hit ) );
    }

    target->on_hit( &here, z, hit,  z->type->melee_skill );
    player_character.check_dead_state( &here );

    return true;
}

bool mattack::fungus_bristle( monster *z )
{
    map &here = target_map( z );

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( player_character.has_trait( trait_THRESH_MARLOSS ) ||
        player_character.has_trait( trait_THRESH_MYCUS ) ) {
        z->friendly = 1;
    }
    Creature *target = z->attack_target();
    if( target == nullptr ||
        !z->is_adjacent( target, true ) ||
        !z->sees( here, *target ) ) {
        return false;
    }

    game_message_type msg_type = ( target->world() != nullptr &&
                                   target == target->world()->primary_character() ) ?
                                 m_warning : m_neutral;

    add_msg_if_player_sees( *z, msg_type, _( "The %1$s swipes at %2$s with a barbed tendril!" ),
                            z->name(), target->disp_name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_cut,
                               ccb::sim::random::range( player_character.world(),  7, 16 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = target->deal_damage( z, hit, dam_inst ).total_damage();
    if( dam > 0 ) {
        //~ 1$s is monster name, 2$s bodypart in accusative
        target->add_msg_if_player( m_bad, _( "The %1$s sinks several needlelike barbs into your %2$s!" ),
                                   z->name(), body_part_name_accusative( hit ) );
        // no fungal infection if it is a bionic limb
        if( !hit->has_flag( json_flag_BIONIC_LIMB ) &&
            ccb::sim::random::chance( player_character.world(),  15 - dam ) ) {
            target->add_effect( effect_fungus, 20_minutes, true );
            target->add_msg_if_player( m_warning,
                                       _( "You feel thousands of live spores pumping into you…" ) );
        }
    } else {
        //~ 1$s is monster name, 2$s bodypart in accusative
        target->add_msg_if_player( _( "The %1$s slashes your %2$s, but your armor protects you." ),
                                   z->name(), body_part_name_accusative( hit ) );
    }

    target->on_hit( &here, z, hit,  z->type->melee_skill );

    return true;
}

bool mattack::fungus_growth( monster *z )
{
    add_msg_if_player_sees( *z, m_warning, _( "The %s grows into an adult!" ), z->name() );
    z->poly( mon_fungaloid );

    return false;
}

bool mattack::fungus_sprout( monster *z )
{
    // To avoid map shift weirdness
    bool push_player = false;
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    for( const tripoint_bub_ms &dest : target_map( z ).points_in_radius( z->pos_bub(), 1 ) ) {
        if( player_character.pos_bub() == dest ) {
            push_player = true;
        }
        if( monster *const wall = ccb::domains::game::place_critter_at( *rt, mon_fungal_wall, dest ) ) {
            ccb::domains::creatures::make_ally( *wall,  *z );
        }
    }

    if( push_player ) {
        const units::angle angle = coord_to_angle( z->pos_bub(), player_character.pos_bub() );
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "You're shoved away as a fungal wall grows!" ) );
        ccb::domains::game::fling_creature( *rt, &player_character, angle,
                                            ccb::sim::random::range( player_character.world(), 10, 50 ) );
    }

    return true;
}

bool mattack::fungal_trail( monster *z )
{
    fungal_effects fe;
    fe.spread_fungus( target_map( z ), z->pos_bub() );
    return false;
}

bool mattack::plant( monster *z )
{
    map &here = target_map( z );
    fungal_effects fe;
    const tripoint_bub_ms monster_position = z->pos_bub();
    const bool is_fungi = here.has_flag_ter( ter_furn_flag::TFLAG_FUNGUS, monster_position );
    // Spores taking seed and growing into a fungaloid
    fe.spread_fungus( here, monster_position );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    if( is_fungi && ccb::sim::random::chance( rt, 10 + rt->creatures()->num_creatures() / 5 ) ) {
        add_msg_if_player_sees( *z, m_warning, _( "The %s takes seed and becomes a young fungaloid!" ),
                                z->name() );

        z->poly( mon_fungaloid_young );
        z->mod_moves( -to_moves<int>( 10_seconds ) ); // It takes a while
        return false;
    } else {
        add_msg_if_player_sees( *z, _( "The %s falls to the ground and bursts!" ), z->name() );
        z->set_hp( 0 );
        // Try fungifying once again
        fe.spread_fungus( here, monster_position );
        return true;
    }
}

bool mattack::triffid_growth( monster *z )
{
    add_msg_if_player_sees( *z, m_warning, _( "The %s young triffid grows into an adult!" ),
                            z->name() );
    z->poly( mon_triffid );

    return false;
}

bool mattack::leech_spawner( monster *z )
{
    const map &here = target_map( z );

    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr && rt->creatures() != nullptr );
    const viewer &player_view = *rt->player_view();
    const bool u_see = player_view.sees( here, *z );
    std::list<monster *> allies;
    for( monster &candidate : rt->creatures()->all_monsters() ) {
        if( candidate.in_species( species_LEECH_PLANT ) && !( candidate.has_flag( mon_flag_IMMOBILE ) ||
                candidate.has_flag( json_flag_CANNOT_MOVE ) ) ) {
            allies.push_back( &candidate );
        }
    }
    if( allies.size() > 45 ) {
        return true;
    }
    const int monsters_spawned = ccb::sim::random::range( here.world(),  1, 4 );
    const mtype_id monster_type = ccb::sim::random::chance( here.world(),
                                  3 ) ? mon_leech_root_runner : mon_leech_root_drone;
    for( int i = 0; i < monsters_spawned; i++ ) {
        if( monster *const new_mon = ccb::domains::game::place_critter_around( *rt, monster_type,
                                     z->pos_bub( here ), 1 ) ) {
            if( u_see ) {
                ccb::sim::messages::push( here.world(),  m_warning,
                                          _( "An egg pod ruptures and a %s crawls out from the remains!" ), new_mon->name() );
            }
            if( ccb::sim::random::chance( here.world(),  25 ) ) {
                z->poly( mon_leech_stalk );
                if( u_see ) {
                    ccb::sim::messages::push( here.world(),  m_warning,
                                              _( "Resplendent fronds emerge from the still intact pods!" ) );
                }
            }
        }
    }
    return true;
}

bool mattack::mon_leech_evolution( monster *z )
{
    const bool is_queen = z->has_flag( mon_flag_QUEEN );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    std::list<monster *> queens;
    for( monster &candidate : rt->creatures()->all_monsters() ) {
        if( candidate.in_species( species_LEECH_PLANT ) && candidate.has_flag( mon_flag_QUEEN ) &&
            rl_dist( z->pos_bub(), candidate.pos_bub() ) < 35 ) {
            queens.push_back( &candidate );
        }
    }
    if( !is_queen ) {
        if( queens.empty() ) {
            z->poly( mon_leech_blossom );
            z->set_hp( z->get_hp_max() );
            add_msg_if_player_sees( *z, m_warning, _( "The %s blooms into flowers!" ), z->name() );
        }
    }
    return true;
}
