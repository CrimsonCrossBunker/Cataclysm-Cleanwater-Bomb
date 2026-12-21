#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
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

static const ammo_effect_str_id ammo_effect_NO_OVERSHOOT( "NO_OVERSHOOT" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_paralyzepoison( "paralyzepoison" );
static const efftype_id effect_rat( "rat" );
static const efftype_id effect_slimed( "slimed" );
static const efftype_id effect_social_dissatisfied( "social_dissatisfied" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const material_id material_flesh( "flesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );
static const morale_type morale_support( "morale_support" );
static const mtype_id mon_blob( "mon_blob" );
static const mtype_id mon_blob_brain( "mon_blob_brain" );
static const mtype_id mon_blob_large( "mon_blob_large" );
static const mtype_id mon_blob_small( "mon_blob_small" );
static const mtype_id mon_headless_dog_thing( "mon_headless_dog_thing" );
static const mtype_id mon_zombie_dancer( "mon_zombie_dancer" );
static const mtype_id mon_zombie_jackson( "mon_zombie_jackson" );
static const species_id species_SLIME( "SLIME" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static Creature *sting_get_target( monster *z, float range = 5.0f )
{
    const map &here = target_map( z );

    Creature *target = z->attack_target();

    if( target == nullptr ) {
        return nullptr;
    }

    // Can't see/reach target, no attack
    if( !z->sees( here,  *target ) ||
        !here.clear_path( z->pos_bub(), target->pos_bub(), range, 1, 100 ) ) {
        return nullptr;
    }

    return rl_dist( z->pos_abs(), target->pos_abs() ) <= range ? target : nullptr;
}

static bool sting_shoot( monster *z, Creature *target, damage_instance &dam, float range )
{
    if( target->uncanny_dodge() ) {
        target->add_msg_if_player( m_bad, _( "The %s shoots a dart but you dodge it." ),
                                   z->name() );
        return false;
    }

    projectile proj;
    proj.speed = 10;
    proj.range = range;
    proj.impact.add( dam );
    proj.proj_effects.insert( ammo_effect_NO_OVERSHOOT );

    dealt_projectile_attack atk;
    projectile_attack( atk, proj, &target_map( z ), z->pos_bub(), target->pos_bub(),
                       dispersion_sources{ 500 }, z );
    if( atk.dealt_dam.total_damage() > 0 ) {
        target->add_msg_if_player( m_bad, _( "The %s shoots a dart into you!" ), z->name() );
        // whether this function returns true determines whether it applies a status effect like paralysis or mutation
        if( atk.dealt_dam.bp_hit->has_flag( json_flag_BIONIC_LIMB ) ) {
            return false;
        } else {
            return true;
        }
    } else {
        if( atk.missed_by == 1 ) {
            target->add_msg_if_player( m_good,
                                       _( "The %s shoots a dart at you, but misses!" ),
                                       z->name() );
        } else {
            target->add_msg_if_player( m_good,
                                       _( "The %s shoots a dart but it bounces off your armor." ),
                                       z->name() );
        }
        return false;
    }
}

bool mattack::disappear( monster *z )
{
    z->set_hp( 0 );
    return true;
}

bool mattack::depart( monster *z )
{
    map &here = target_map( z );
    if( z->has_flag( mon_flag_FLIES ) && here.is_outside( z->pos_bub() ) ) {
        add_msg_if_player_sees( *z, m_info, _( "The %s turns to a steady climb before departing." ),
                                z->name() );
    } else {
        add_msg_if_player_sees( *z, m_info, _( "The %s departs." ), z->name() );
    }
    z->no_corpse_quiet = true;
    z->no_extra_death_drops = true;
    z->die( &here, nullptr );
    return true;
}

static void poly_keep_speed( monster &mon, const mtype_id &id )
{
    // Retain old speed after polymorph
    // This prevents blobs regenerating speed through polymorphs
    // and thus replicating indefinitely, covering entire map
    const int old_speed = mon.get_speed_base();
    mon.poly( id );
    mon.set_speed_base( old_speed );
}

static bool blobify( monster &blob, monster &target )
{
    //~ %1$s and %2$s - monster names
    add_msg_if_player_sees( target, m_warning, _( "%1$s is engulfed by %2$s!" ),
                            target.disp_name(), blob.disp_name() );
    switch( target.get_size() ) {
        case creature_size::tiny:
            // Just consume it
            target.set_hp( 0 );
            blob.set_speed_base( blob.get_speed_base() + 5 );
            return false;
        case creature_size::small:
            target.poly( mon_blob_small );
            break;
        case creature_size::medium:
            target.poly( mon_blob );
            break;
        case creature_size::large:
            target.poly( mon_blob_large );
            break;
        case creature_size::huge:
            // No polymorphing huge stuff
            target.add_effect( effect_slimed, ccb::sim::random::range( target.world(),  2_turns, 10_turns ) );
            break;
        default:
            debugmsg( "Tried to blobify %s with invalid size: %d",
                      target.disp_name(), static_cast<int>( target.get_size() ) );
            return false;
    }

    ccb::domains::creatures::make_ally( target,  blob );
    return true;
}

bool mattack::formblob( monster *z )
{
    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }

    bool didit = false;
    std::vector<tripoint_bub_ms> pts = closest_points_first( z->pos_bub(), 1, 1 );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &dest : pts ) {
        Creature *critter = creatures.creature_at( dest );
        if( critter == nullptr ) {
            if( z->get_speed_base() > mon_blob_small->speed + 35 &&
                ccb::sim::random::range( rt, 0,
                                         250 ) < z->get_speed_base() ) {
                // If we're big enough, spawn a baby blob.
                shared_ptr_fast<monster> mon = make_shared_fast<monster>( mon_blob_small );
                mon->bind_world( rt );
                mon->ammo = mon->type->starting_ammo;
                if( mon->will_move_to( dest ) && mon->know_danger_at( dest ) ) {
                    didit = true;
                    z->set_speed_base( z->get_speed_base() - mon_blob_small->speed );
                    if( monster *const blob = ccb::domains::game::place_critter_around( *rt, mon, dest, 0 ) ) {
                        ccb::domains::creatures::make_ally( *blob,  *z );
                    }
                    break;
                }
            }

            continue;
        }

        if( critter->has_multi_part_anatomy() ) {
            // If we hit the player or some NPC, cover them with slime
            didit = true;
            // TODO: Add some sort of a resistance/dodge roll
            critter->add_effect( effect_slimed,
                                 ccb::sim::random::range( ( z != nullptr ? z->world() : nullptr ),  0_turns,
                                         1_turns * z->get_hp() ) );
            break;
        }

        monster *othermon_ptr = creatures.creature_at<monster>( dest );
        if( othermon_ptr == nullptr ) {
            continue;
        }
        monster &othermon = *othermon_ptr;
        // Hit a monster.  If it's a blob, give it our speed.  Otherwise, blobify it?
        if( othermon.type->in_species( species_SLIME ) ) {
            if( othermon.type->id == mon_blob_brain ) {
                // Brain blobs don't get sped up, they heal at the cost of the other blob.
                // But only if they are hurt badly.
                const int othermon_half_hp = othermon.get_hp_max() / 2;
                if( othermon.get_hp() < othermon_half_hp ) {
                    const int heal_value = std::min( z->get_speed_base(), othermon_half_hp - othermon.get_hp() );
                    othermon.heal( heal_value, true );
                    if( heal_value >= z->get_speed_base() ) {
                        z->set_speed_base( 0 );
                        z->set_hp( 0 );
                        return true;
                    } else {
                        didit = true;
                        z->set_speed_base( z->get_speed_base() - heal_value );
                    }
                }
                continue;
            }

            if( z->get_speed_base() > 40 ) {
                didit = true;
                othermon.set_speed_base( othermon.get_speed_base() + 5 );
                z->set_speed_base( z->get_speed_base() - 5 );
                if( othermon.type->id == mon_blob_small &&
                    othermon.get_speed_base() >= mon_blob_small->speed + 10 ) {
                    poly_keep_speed( othermon, mon_blob );
                } else if( othermon.type->id == mon_blob && othermon.get_speed_base() >= mon_blob->speed + 10 ) {
                    poly_keep_speed( othermon, mon_blob_large );
                }
            } else if( ccb::sim::random::chance( ( z != nullptr ? z->world() : nullptr ),
                                                 z->get_speed_base() ) ) {
                othermon.set_speed_base( othermon.get_speed_base() + z->get_speed_base() );
                z->set_speed_base( 0 );
                z->set_hp( 0 );
                if( othermon.type->id == mon_blob_small &&
                    othermon.get_speed_base() >= mon_blob_small->speed + 10 ) {
                    poly_keep_speed( othermon, mon_blob );
                } else if( othermon.type->id == mon_blob && othermon.get_speed_base() >= mon_blob->speed + 10 ) {
                    poly_keep_speed( othermon, mon_blob_large );
                }
                return true;
            }
        } else if( ( othermon.made_of( material_flesh ) ||
                     othermon.made_of( material_veggy ) ||
                     othermon.made_of( material_iflesh ) ) &&
                   ccb::sim::random::range( ( z != nullptr ? z->world() : nullptr ),  0,
                                            z->get_hp() ) > ccb::sim::random::range( ( z != nullptr ? z->world() : nullptr ),
                                                    othermon.get_hp() / 2, othermon.get_hp() ) ) {
            didit = blobify( *z, othermon );
        }
    }

    if( didit ) { // We did SOMEthing.
        if( z->type->id == mon_blob && z->get_speed_base() <= mon_blob_small->speed ) {
            // We shrank!
            poly_keep_speed( *z, mon_blob_small );
        } else if( z->type->id == mon_blob_large && z->get_speed_base() <= mon_blob->speed ) {
            // We shrank!
            poly_keep_speed( *z, mon_blob );
        }

        z->set_moves( 0 );
        return true;
    }

    return true; // consider returning false to try again immediately if nothing happened?
}

bool mattack::callblobs( monster *z )
{
    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }
    // The huge brain blob interposes other blobs between it and any threat.
    // For the moment just target the player, this gets a bit more complicated
    // if we want to deal with NPCS and friendly monsters as well.
    // The strategy is to send about 1/3 of the available blobs after the player,
    // and keep the rest near the brain blob for protection.
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    const tripoint_abs_ms enemy = rt->player().pos_abs();
    const std::vector<tripoint_abs_ms> nearby_points = closest_points_first( z->pos_abs(), 3 );
    std::list<monster *> allies;
    for( monster &candidate : rt->creatures()->all_monsters() ) {
        if( candidate.type->in_species( species_SLIME ) && candidate.type->id != mon_blob_brain ) {
            // Just give the allies consistent assignments.
            // Don't worry about trying to make the orders optimal.
            allies.push_back( &candidate );
        }
    }
    // 1/3 of the available blobs, unless they would fill the entire area near the brain.
    const int num_guards = std::min( allies.size() / 3, nearby_points.size() );
    int guards = 0;
    for( std::list<monster *>::iterator ally = allies.begin();
         ally != allies.end(); ++ally, ++guards ) {
        tripoint_abs_ms post = enemy;
        if( guards < num_guards ) {
            // Each guard is assigned a spot in the nearby_points vector based on their order.
            int assigned_spot = ( nearby_points.size() * guards ) / num_guards;
            post = nearby_points[ assigned_spot ];
        }
        ( *ally )->set_dest( post );
        if( !( *ally )->has_effect( effect_controlled ) ) {
            ( *ally )->add_effect( effect_controlled, 1_turns, true );
        }
    }
    // This is telepathy, doesn't take any moves.

    return true;
}

bool mattack::jackson( monster *z )
{
    // Jackson draws nearby zombies into the dance.
    const std::vector<tripoint_abs_ms> nearby_points = closest_points_first( z->pos_abs(), 3 );
    std::list<monster *> allies;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( monster &candidate : rt->creatures()->all_monsters() ) {
        if( candidate.type->in_species( species_ZOMBIE ) && candidate.type->id != mon_zombie_jackson ) {
            // Just give the allies consistent assignments.
            // Don't worry about trying to make the orders optimal.
            allies.push_back( &candidate );
        }
    }
    const int num_dancers = std::min( allies.size(), nearby_points.size() );
    int dancers = 0;
    bool converted = false;
    for( auto ally = allies.begin(); ally != allies.end(); ++ally, ++dancers ) {
        tripoint_abs_ms post = z->pos_abs();
        if( dancers < num_dancers ) {
            // Each dancer is assigned a spot in the nearby_points vector based on their order.
            int assigned_spot = ( nearby_points.size() * dancers ) / num_dancers;
            post = nearby_points[ assigned_spot ];
        }
        if( ( *ally )->type->id != mon_zombie_dancer ) {
            ( *ally )->poly( mon_zombie_dancer );
            converted = true;
        }
        ( *ally )->set_dest( post );
        if( !( *ally )->has_effect( effect_controlled ) ) {
            ( *ally )->add_effect( effect_controlled, 1_turns, true );
        }
    }
    // Did we convert anybody?
    if( converted ) {
        add_msg_if_player_sees( *z, m_warning, _( "The %s lets out a high-pitched cry!" ), z->name() );
    }
    // This is telepathy, doesn't take any moves.
    return true;
}

bool mattack::dance( monster *z )
{
    const map &here = target_map( z );

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    if( player_view.sees( here, *z ) ) {
        switch( ccb::sim::random::range( here.world(),  1, 10 ) ) {
            case 1:
                ccb::sim::messages::push( here.world(),  m_neutral,
                                          _( "The %s swings its arms from side to side!" ), z->name() );
                break;
            case 2:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s does some fancy footwork!" ),
                                          z->name() );
                break;
            case 3:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s shrugs its shoulders!" ),
                                          z->name() );
                break;
            case 4:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s spins in place!" ), z->name() );
                break;
            case 5:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s crouches on the ground!" ),
                                          z->name() );
                break;
            case 6:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s looks left and right!" ),
                                          z->name() );
                break;
            case 7:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s jumps back and forth!" ),
                                          z->name() );
                break;
            case 8:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s raises its arms in the air!" ),
                                          z->name() );
                break;
            case 9:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s swings its hips!" ), z->name() );
                break;
            case 10:
                ccb::sim::messages::push( here.world(),  m_neutral, _( "The %s claps!" ), z->name() );
                break;
        }
    }

    return true;
}

bool mattack::dogthing( monster *z )
{
    map &here = target_map( z );

    if( z == nullptr ) {
        // TODO: replace pointers with references
        return false;
    }

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    if( !ccb::sim::random::chance( here.world(),  3 ) || !player_view.sees( here, *z ) ) {
        return false;
    }

    ccb::sim::messages::push( here.world(),
                              _( "The %s's head explodes in a mass of roiling tentacles!" ),
                              z->name() );

    ccb::domains::maps::add_splash( here,  z->bloodType(), z->pos_bub(), 2, 3 );

    z->friendly = 0;
    z->poly( mon_headless_dog_thing );

    return false;
}

bool mattack::para_sting( monster *z )
{
    const float range = 4.0f;
    Creature *target = sting_get_target( z, range );
    if( target == nullptr ) {
        return false;
    }

    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    damage_instance dam = damage_instance();
    dam.add_damage( damage_stab, 6, 8, 0.8, 1 );
    bool hit = sting_shoot( z, target, dam, range );
    if( hit ) {
        target->add_msg_if_player( m_bad, _( "You feel poison enter your body!" ) );
        target->add_effect( effect_paralyzepoison, 5_minutes );
    }

    return true;
}

bool mattack::ratking( monster *z )
{
    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    // Disable z-level ratting or it can get silly
    if( rl_dist( z->pos_bub(), player_character.pos_bub() ) > 50 ||
        z->posz() != player_character.posz() ) {
        return false;
    }

    switch( ccb::sim::random::range( player_character.world(),  1, 5 ) ) { // What do we say?
        case 1:
            ccb::sim::messages::push( player_character.world(),  m_warning, _( "\"YOU… ARE FILTH…\"" ) );
            break;
        case 2:
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "\"VERMIN… YOU ARE VERMIN…\"" ) );
            break;
        case 3:
            ccb::sim::messages::push( player_character.world(),  m_warning, _( "\"LEAVE NOW…\"" ) );
            break;
        case 4:
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "\"WE… WILL FEAST… UPON YOU…\"" ) );
            break;
        case 5:
            ccb::sim::messages::push( player_character.world(),  m_warning, _( "\"FOUL INTERLOPER…\"" ) );
            break;
    }
    if( rl_dist( z->pos_bub(), player_character.pos_bub() ) <= 10 ) {
        player_character.add_effect( effect_rat, 3_minutes );
    }

    return true;
}

bool mattack::slimespring( monster *z )
{
    const map &here = target_map( z );

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( rl_dist( z->pos_abs(), player_character.pos_abs() ) > 30 ) {
        return false;
    }

    // This morale buff effect could get spammy
    if( player_character.get_morale_level() <= 1 ) {
        ccb::sim::messages::push( player_character.world(),  m_good, "%s",
                                  SNIPPET.random_from_category( "slime_cheers",
                                          player_character.world() ).value_or( translation() ) );
        player_character.add_morale( morale_support, 10, 50 );
    }
    // They will stave off loneliness, but aren't a substitute for real friends.
    if( player_character.has_effect( effect_social_dissatisfied ) ) {
        ccb::sim::messages::push( player_character.world(),  m_good, "%s",
                                  SNIPPET.random_from_category( "slime_cheers",
                                          player_character.world() ).value_or( translation() ) );
        player_character.remove_effect( effect_social_dissatisfied );
    }
    if( rl_dist( z->pos_abs(), player_character.pos_abs() ) <= 3 &&
        z->sees( here, player_character ) ) {
        if( player_character.has_effect( effect_bleed ) ||
            player_character.has_effect( effect_bite ) ) {
            //~ Lowercase is intended: they're small voices.
            ccb::sim::messages::push( player_character.world(),  _( "\"let me help!\"" ) );
            // Yes, your slime microbian(s) handle/don't all Bad Damage at the same time.
            for( const bodypart_id &bp_healed :
                 player_character.get_all_body_parts( get_body_part_flags::only_main ) ) {
                if( player_character.has_effect( effect_bite, bp_healed.id() ) ) {
                    if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
                        player_character.remove_effect( effect_bite, bp_healed );
                        ccb::sim::messages::push( player_character.world(),  m_good, _( "The slime cleans you out!" ) );
                    } else {
                        ccb::sim::messages::push( player_character.world(),
                                                  _( "The slime flows over you, but your gouges still ache." ) );
                    }
                }
                if( player_character.has_effect( effect_bleed, bp_healed.id() ) ) {
                    if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
                        effect &e = player_character.get_effect( effect_bleed, bp_healed );
                        e.mod_duration( -e.get_int_dur_factor() * ccb::sim::random::range( player_character.world(),  1,
                                        5 ) );
                        ccb::sim::messages::push( player_character.world(),  m_good,
                                                  _( "The slime seals up your leaks!" ) );
                    } else {
                        ccb::sim::messages::push( player_character.world(),
                                                  _( "The slime flows over you, but your fluids are still leaking." ) );
                    }
                }
            }
        }
    }
    return true;
}
