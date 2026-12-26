#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_pet_ops.h"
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

static const activity_id ACT_RELOAD( "ACT_RELOAD" );
static const ammo_effect_str_id ammo_effect_DRAW_AS_LINE( "DRAW_AS_LINE" );
static const ammo_effect_str_id ammo_effect_JET( "JET" );
static const ammo_effect_str_id ammo_effect_NO_DAMAGE_SCALING( "NO_DAMAGE_SCALING" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_NO_OVERSHOOT( "NO_OVERSHOOT" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_corroding( "corroding" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_raising( "raising" );
static const limb_score_id limb_score_grip( "grip" );
static const material_id material_budget_steel( "budget_steel" );
static const material_id material_ch_steel( "ch_steel" );
static const material_id material_hc_steel( "hc_steel" );
static const material_id material_iron( "iron" );
static const material_id material_lc_steel( "lc_steel" );
static const material_id material_mc_steel( "mc_steel" );
static const material_id material_qt_steel( "qt_steel" );
static const material_id material_steel( "steel" );
static const skill_id skill_melee( "melee" );
static const species_id species_ZOMBIE( "ZOMBIE" );

bool mattack::acid( monster *z )
{
    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    map &here = target_map( z );
    // Can't see/reach target, no attack
    if( !z->sees( here,  *target ) ||
        !here.clear_path( z->pos_bub(), target->pos_bub(), 10, 1, 100 ) ) {
        return false;
    }
    // It takes a while
    z->mod_moves( -to_moves<int>( 3_seconds ) );
    sounds::sound( here.world(), z->pos_bub(), 4, sounds::sound_t::combat, _( "a spitting noise." ),
                   false, "misc", "spitting" );

    projectile proj;
    proj.speed = 10;
    // Mostly just for momentum
    proj.impact.add_damage( damage_acid, 5 );
    proj.range = 10;
    proj.proj_effects.insert( ammo_effect_NO_OVERSHOOT );
    dealt_projectile_attack dealt;
    projectile_attack( dealt, proj, &here, z->pos_bub(), target->pos_bub(),
                       dispersion_sources{ 5400 }, z );
    const tripoint_bub_ms &hitp = dealt.end_point ;
    const Creature *hit_critter = dealt.last_hit_critter;
    if( hit_critter == nullptr && ccb::domains::maps::hit_with_acid( here,  hitp ) ) {
        add_msg_if_player_sees( here.world(), hitp, _( "A glob of acid hits the %s!" ),
                                here.tername( hitp ) );
        if( here.impassable( hitp ) ) {
            // TODO: Allow it to spill on the side it hit from
            return true;
        }
    }

    for( int i = -3; i <= 3; i++ ) {
        for( int j = -3; j <= 3; j++ ) {
            tripoint_bub_ms dest = hitp + tripoint_rel_ms( i, j, 0 );
            if( here.passable( dest ) &&
                here.clear_path( dest, hitp, 6, 1, 100 ) &&
                ( ( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  std::abs( j ) ) &&
                    ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  std::abs( i ) ) ) ||
                  ( i == 0 && j == 0 ) ) ) {
                here.add_field( dest, fd_acid, 2 );
            }
        }
    }

    return true;
}

bool mattack::acid_barf( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    // Let it be used on non-player creatures
    Creature *target = z->attack_target();
    if( target == nullptr || !z->is_adjacent( target, false ) ) {
        return false;
    }

    z->mod_moves( -to_moves<int>( 1_seconds ) * 0.8 );
    // Make sure it happens before uncanny dodge
    here.add_field( target->pos_bub(), fd_acid, 1 );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_acid,
                               ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  5, 12 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_warning : m_info;
        target->add_msg_player_or_npc( msg_type,
                                       _( "The %s barfs acid at you, but you dodge!" ),
                                       _( "The %s barfs acid at <npcname>, but they dodge!" ),
                                       z->name() );

        target->on_dodge( z, z->type->melee_skill * 2 );
        return true;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = target->deal_damage( z,  hit, dam_inst ).total_damage();

    target->add_env_effect( effect_corroding, hit, 5, time_duration::from_turns( dam / 2 + 5 ), hit );

    if( dam > 0 ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_bad : m_info;
        target->add_msg_player_or_npc( msg_type,
                                       //~ 1$s is monster name, 2$s bodypart in accusative
                                       _( "The %1$s barfs acid on your %2$s for %3$d damage!" ),
                                       //~ 1$s is monster name, 2$s bodypart in accusative
                                       _( "The %1$s barfs acid on <npcname>'s %2$s for %3$d damage!" ),
                                       z->name(),
                                       body_part_name_accusative( hit ),
                                       dam );

        if( hit == bodypart_id( "eyes" ) ) {
            target->add_env_effect( effect_blind, bodypart_id( "eyes" ), 3, 1_minutes );
        }
    } else {
        target->add_msg_player_or_npc(
            _( "The %1$s barfs acid on your %2$s, but it washes off the armor!" ),
            _( "The %1$s barfs acid on <npcname>'s %2$s, but it washes off the armor!" ),
            z->name(),
            body_part_name_accusative( hit ) );
    }

    target->on_hit( &here, z, hit,  z->type->melee_skill );

    return true;
}

bool mattack::shockstorm( monster *z )
{
    map &here = target_map( z );
    const tripoint_bub_ms z_pos = z->pos_bub( here );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();

    if( target == nullptr ) {
        return false;
    }

    const tripoint_bub_ms target_pos = target->pos_bub( here );

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    bool seen = player_character.sees( here, *z );

    bool can_attack = z->sees( here, *target ) && rl_dist( z->pos_abs(), target->pos_abs() ) <= 12;
    std::vector<tripoint_bub_ms> path = ccb::domains::maps::find_clear_path( here,  z_pos, target_pos );
    for( const tripoint_bub_ms &point : path ) {
        if( here.impassable( point ) &&
            !( here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, point ) ||
               here.has_flag( ter_furn_flag::TFLAG_PERMEABLE, point ) ) ) {
            can_attack = false;
            break;
        }
    }

    // Can't see/reach target, no attack
    if( !can_attack ) {
        return false;
    }

    // It takes a while
    z->mod_moves( -to_moves<int>( 1_seconds ) * 0.5 );

    if( seen ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_bad : m_neutral;
        ccb::sim::messages::push( player_character.world(),  msg_type,
                                  _( "A bolt of electricity arcs towards %s!" ), target->disp_name() );
    }
    if( !player_character.is_deaf() ) {
        sfx::play_variant_sound( rt, "fire_gun", "bio_lightning", sfx::get_heard_volume( rt, z_pos ) );
    }
    tripoint_bub_ms tarp( target_pos.x() + ccb::sim::random::range( player_character.world(),  -1,
                          1 ) + ccb::sim::random::range( player_character.world(),  -1, 1 ),
                          target_pos.y() + ccb::sim::random::range( player_character.world(),  -1,
                                  1 ) + ccb::sim::random::range( player_character.world(),  -1, 1 ),
                          target_pos.z() );
    std::vector<tripoint_bub_ms> bolt = line_to( z_pos, tarp, 0, 0 );
    // Fill the LOS with electricity
    for( tripoint_bub_ms &i : bolt ) {
        if( !ccb::sim::random::chance( player_character.world(),  4 ) ) {
            here.add_field( i, fd_electricity, ccb::sim::random::range( player_character.world(),  1, 3 ) );
        }
    }

    // 3x3 cloud of electricity at the square hit
    for( const tripoint_bub_ms &dest : here.points_in_radius( tarp, 1 ) ) {
        if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
            here.add_field( dest, fd_electricity, ccb::sim::random::range( player_character.world(),  4, 10 ) );
        }
    }

    return true;
}

bool mattack::shocking_reveal( monster *z )
{
    shockstorm( z );
    const translation WHAT_A_SCOOP = SNIPPET.random_from_category( "clickbait",
                                     ( z != nullptr ? z->world() : nullptr ) ).value_or(
                                         translation() );
    sounds::sound( z != nullptr ? z->world() : nullptr, z->pos_bub(), 10, sounds::sound_t::alert,
                   string_format( _( "the %s obnoxiously yelling \"%s!!!\"" ),
                                  z->name(), WHAT_A_SCOOP ) );
    return true;
}

bool mattack::pull_metal_weapon( monster *z )
{
    map &here = target_map( z );

    ////////////////////////////////////////////////////////////////////////////////////////////////
    // Constants and Configuration

    // max distance that "pull_metal_weapon" can be applied to the target.
    constexpr int max_distance = 12;

    // attack movement costs
    constexpr int att_cost_pull = 150;

    // minimum str to resist "pull_metal_weapon"
    constexpr int min_str = 4;

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    // Can't see/reach target, no attack
    if( !z->sees( here, *target ) || !here.clear_path( z->pos_bub( here ), target->pos_bub( here ),
            max_distance, 1, 100 ) ) {
        return false;
    }
    Character *foe = dynamic_cast< Character * >( target );
    if( foe != nullptr ) {
        // Wielded steel or iron items except for built-in things like bionic claws or monomolecular blade
        const item_location weapon = foe->get_wielded_item();
        if( weapon ) {
            const int metal_portion = weapon->made_of( material_budget_steel ) +
                                      weapon->made_of( material_ch_steel ) +
                                      weapon->made_of( material_hc_steel ) +
                                      weapon->made_of( material_iron ) +
                                      weapon->made_of( material_lc_steel ) +
                                      weapon->made_of( material_mc_steel ) +
                                      weapon->made_of( material_qt_steel ) +
                                      weapon->made_of( material_steel );

            // Take the total portion of metal in the item into account
            const float metal_fraction = metal_portion / static_cast<float>( weapon->type->mat_portion_total );
            if( !weapon->has_flag( flag_NO_UNWIELD ) && metal_portion ) {
                const float wp_skill = foe->get_skill_level( skill_melee );
                // It takes a while
                z->mod_moves( -att_cost_pull );
                int success = 100;
                ///\Grip strength increases resistance to pull_metal_weapon special attack
                if( foe->get_str() > min_str ) {
                    ///\EFFECT_MELEE increases resistance to pull_metal_weapon special attack
                    success = std::max( ( 100 * metal_fraction ) - ( 6 * ( foe->get_str() - 6 ) * foe->get_limb_score(
                                            limb_score_grip ) ) - ( 6 * wp_skill ),
                                        0.0f );
                }
                game_message_type m_type = ( foe->world() != nullptr &&
                                             foe == foe->world()->primary_character() ) ?
                                           m_bad : m_neutral;
                if( ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1,
                                             100 ) <= success ) {
                    item pulled_weapon = foe->remove_weapon();
                    projectile proj;
                    proj.speed = 50;
                    proj.impact = damage_instance( damage_bash, pulled_weapon.weight() / 250_gram );
                    // make the projectile stop one tile short to prevent hitting the monster
                    proj.range = rl_dist( foe->pos_bub(), z->pos_bub() ) - 1;
                    proj.proj_effects = { { ammo_effect_NO_ITEM_DAMAGE, ammo_effect_DRAW_AS_LINE, ammo_effect_NO_DAMAGE_SCALING, ammo_effect_JET } };

                    dealt_projectile_attack dealt;
                    projectile_attack( dealt, proj, &here, foe->pos_bub(), z->pos_bub(),
                                       dispersion_sources{ 0 }, z );
                    here.add_item( dealt.end_point, pulled_weapon );
                    target->add_msg_player_or_npc( m_type, _( "The %s is pulled away from your hands!" ),
                                                   _( "The %s is pulled away from <npcname>'s hands!" ), pulled_weapon.tname() );
                    if( foe->has_activity( ACT_RELOAD ) ) {
                        foe->cancel_activity();
                    }
                    foe->body_state().recoil = MAX_RECOIL;
                } else {
                    target->add_msg_player_or_npc( m_type,
                                                   _( "The %s unsuccessfully attempts to pull your weapon away." ),
                                                   _( "The %s unsuccessfully attempts to pull <npcname>'s weapon away." ), z->name() );
                }
            }
        }
    }

    return true;
}

namespace
{

void revive_selected_corpse( monster *z, map &here, Character &player_character,
                             const bool sees_necromancer,
                             const std::pair<tripoint_bub_ms, item *> &raised )
{
    cata_assert( raised.second );
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
    const float corpse_damage = raised.second->damage_level();
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    if( !ccb::domains::game::revive_corpse( *rt, raised.first, *raised.second ) ) {
        return;
    }
    here.i_rem( raised.first, raised.second );
    if( here.tr_at( raised.first ) == trap_id( "tr_dormant_corpse" ) ) {
        here.remove_trap( raised.first );
    }
    if( sees_necromancer ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "You feel a strange pulse of energy from the %s." ), z->name() );
    }
    z->remove_effect( effect_raising );
    z->mod_moves( -z->type->speed );
    const float speed_penalty = 0.1 + ( corpse_damage * 0.1 );
    z->set_speed_base( z->get_speed_base() - speed_penalty * z->type->speed );
    monster *const zed = creatures.creature_at<monster>( raised.first );
    if( !zed ) {
        debugmsg( "Misplaced or failed to revive a zombie corpse" );
        return;
    }
    ccb::domains::creatures::make_ally( *zed,  *z );
    if( player_character.sees( here, *zed ) ) {
        ccb::sim::messages::push( player_character.world(),  m_warning,
                                  _( "A nearby %s rises from the dead!" ), zed->name() );
    } else if( sees_necromancer ) {
        ccb::sim::messages::push( player_character.world(),  m_info, _( "But nothing seems to happen." ) );
    }
}

} // namespace

bool mattack::resurrect( monster *z )
{
    map &here = target_map( z );

    if( ccb::sim::random::chance( here.world(),
                                  static_cast<int>( 15 * static_cast<double>( z->get_speed_base() ) /
                                          static_cast<double>( z->type->speed ) ) ) ) {
        z->set_speed_base( std::min( z->type->speed,
                                     static_cast<int>( z->get_speed_base() + .1 * z->type->speed ) ) );
    }

    int raising_level = 0;
    if( z->has_effect( effect_raising ) ) {
        raising_level = z->get_effect_int( effect_raising ) * 40;
    }

    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    const bool sees_necromancer = player_character.sees( here, *z );
    std::vector<std::pair<tripoint_bub_ms, item *>> corpses;
    const int range = 10;
    bool found_eligible_corpse = false;
    int lowest_raise_score = INT_MAX;
    std::unordered_map<tripoint_bub_ms, bool> sees_and_is_empty_cache;
    auto sees_and_is_empty = [&sees_and_is_empty_cache, &z, &here, rt]( const tripoint_bub_ms & T ) {
        auto iter = sees_and_is_empty_cache.find( T );
        if( iter != sees_and_is_empty_cache.end() ) {
            return iter->second;
        }
        sees_and_is_empty_cache[T] = here.sees( z->pos_bub(), T, -1 ) &&
                                     ccb::domains::game::is_empty( *rt, T );
        return sees_and_is_empty_cache[T];
    };

    for( item_location &location : ccb::domains::maps::get_active_items_in_radius( here, z->pos_bub(),
            range, special_item_type::corpse ) ) {
        const tripoint_bub_ms &p = location.pos_bub( here );
        item &i = *location;
        const mtype *mt = ccb::domains::items::get_mtype( i );
        if( !( ccb::domains::items::can_revive( i ) && i.active && mt->has_flag( mon_flag_REVIVES ) &&
               mt->in_species( species_ZOMBIE ) && !mt->has_flag( mon_flag_NO_NECRO ) ) ) {
            continue;
        }
        if( here.get_field_intensity( p, fd_fire ) > 1 || !sees_and_is_empty( p ) ) {
            continue;
        }
        found_eligible_corpse = true;
        if( raising_level == 0 ) {
            if( sees_necromancer ) {
                ccb::sim::messages::push( player_character.world(),  m_info, _( "The %s throws its arms wide." ),
                                          z->name() );
            }
            while( z->get_moves() >= 0 ) {
                z->add_effect( effect_raising, 1_minutes );
                z->mod_moves( -to_moves<int>( 1_seconds ) );
            }
            return false;
        }
        const int raise_score = ( i.damage_level() + 1 ) * mt->hp + i.burnt;
        lowest_raise_score = std::min( lowest_raise_score, raise_score );
        if( raise_score <= raising_level ) {
            corpses.emplace_back( p.raw(), &i );
        }
    }

    if( corpses.empty() ) {
        if( found_eligible_corpse ) {
            if( sees_necromancer &&
                ccb::sim::random::ratio( player_character.world(),  1, std::sqrt( lowest_raise_score / 30.0 ) ) ) {
                ccb::sim::messages::push( player_character.world(),  m_info, _( "The %s gesticulates wildly." ),
                                          z->name() );
            }
            while( z->get_moves() >= 0 ) {
                z->add_effect( effect_raising, 1_minutes );
                z->mod_moves( -to_moves<int>( 1_seconds ) );
                return false;
            }
        } else if( raising_level != 0 ) {
            z->remove_effect( effect_raising );
        }
        const bool allies = rt->creatures()->get_creature_if( [&]( const Creature & critter ) {
            return &critter != z && critter.has_flag( mon_flag_REVIVES ) &&
                   critter.in_species( species_ZOMBIE ) &&
                   z->attitude_to( critter ) == Creature::Attitude::FRIENDLY &&
                   ccb::internal::mon_split::within_target_range( z, &critter, 10 );
        } );
        z->anger = allies ? 5 : 100;
        return false;
    }

    z->anger = 5;
    if( z->get_speed_base() <= z->type->speed / 2 ) {
        return false;
    }

    revive_selected_corpse( z, here, player_character, sees_necromancer,
                            random_entry( player_character.world(),  corpses ) );
    return true;
}

void mattack::smash_specific( monster *z, Creature *target )
{
    if( target == nullptr || !z->is_adjacent( target, false ) ) {
        return;
    }
    if( z->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        ccb::domains::creatures::use_mech_power( *z,  5_kJ );
    }
    z->set_dest( target->pos_abs() );
    smash( z );
}

// this has been jsonified and isn't used by brutes any longer
bool mattack::smash( monster *z )
{
    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr || !z->is_adjacent( target, false ) ) {
        return false;
    }

    //Don't try to smash immobile targets
    if( target->has_flag( mon_flag_IMMOBILE ) ) {
        return false;
    }

    // Costs lots of moves to give you a little bit of a chance to get away.
    z->mod_moves( -to_moves<int>( 4_seconds ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z ) ) {
        target->add_msg_player_or_npc( _( "The %s takes a powerful swing at you, but you dodge it!" ),
                                       _( "The %s takes a powerful swing at <npcname>, who dodges it!" ),
                                       z->name() );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    target->add_msg_player_or_npc( _( "A blow from the %1$s sends %2$s flying!" ),
                                   _( "A blow from the %s sends <npcname> flying!" ),
                                   z->name(), target->disp_name() );

    // Release the grabbed creature right before the fling
    z->remove_effect( effect_grabbing );

    // TODO: Make this parabolic
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr );
    ccb::domains::game::fling_creature( *rt, target, coord_to_angle( z->pos_bub(), target->pos_bub() ),
                                        z->type->melee_sides * z->type->melee_dice * 3 );

    return true;
}

bool mattack::lunge( monster *z )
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

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    bool seen = player_view.sees( here, *z );
    if( dist > 1 ) {
        if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  5 ) ) {
            // Out of range
            if( dist > 4 || !z->sees( here, *target ) ) {
                return false;
            }
            z->mod_moves( z->get_speed() * 2.0 );
            if( seen ) {
                ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                          _( "The %1$s lunges for %2$s!" ), z->name(), target->disp_name() );
            }
            return true;
        }
        return false;
    }

    if( !z->is_adjacent( target, false ) ) {
        // No attacking up or down - lunging requires contact
        // There could be a lunge down attack, though
        return false;
    }

    z->mod_moves( -to_moves<int>( 1_seconds ) );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_bash,
                               ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  3, 7 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        target->add_msg_player_or_npc( _( "The %1$s lunges at you, but you sidestep it!" ),
                                       _( "The %1$s lunges at <npcname>, but they sidestep it!" ), z->name() );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = target->deal_damage( z, hit, dam_inst ).total_damage();
    if( dam > 0 ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_bad : m_warning;
        target->add_msg_player_or_npc( msg_type,
                                       _( "The %1$s lunges at your %2$s, battering it for %3$d damage!" ),
                                       _( "The %1$s lunges at <npcname>'s %2$s, battering it for %3$d damage!" ),
                                       z->name(), body_part_name( hit ), dam );
    } else {
        target->add_msg_player_or_npc( _( "The %1$s lunges at your %2$s, but your armor prevents injury!" ),
                                       _( "The %1$s lunges at <npcname>'s %2$s, but their armor prevents injury!" ),
                                       z->name(),
                                       body_part_name_accusative( hit ) );
    }
    if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  6 ) ) {
        target->add_effect( effect_downed, 3_turns );
    }
    target->on_hit( &here, z, hit,  z->type->melee_skill );
    target->check_dead_state( &here );
    return true;
}

bool mattack::evolve_kill_strike( monster *z )
{
    map &here = target_map( z );

    Creature *target = z->attack_target();
    if( target == nullptr ||
        !z->is_adjacent( target, false ) ||
        !z->sees( here, *target ) ) {
        return false;
    }
    if( !z->can_act() ) {
        return false;
    }

    z->mod_moves( -to_moves<int>( 1_seconds ) );

    damage_instance damage( z->type->melee_damage );
    damage.mult_damage( 1.33f );
    damage.add( damage_instance( damage_stab, dice( ( target != nullptr ? target->world() : nullptr ),
                                 z->type->melee_dice, z->type->melee_sides ),
                                 z->type->melee_dice_ap + ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),
                                         5, 15 ), 1.0, 0.5 ) );

    if( target->dodge_check( z, bodypart_id( "torso" ), damage ) ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_warning : m_info;
        target->add_msg_player_or_npc( msg_type, _( "The %s lunges at you, but you dodge!" ),
                                       _( "The %s lunges at <npcname>, but they dodge!" ),
                                       z->name() );

        target->on_dodge( z, z->type->melee_skill * 2 );
        target->add_msg_player_or_npc( msg_type, _( "The %s lunges at you, but you dodge!" ),
                                       _( "The %s lunges at <npcname>, but they dodge!" ),
                                       z->name() );
        return true;
    }
    tripoint_abs_ms const target_pos = target->pos_abs();
    const std::string target_name = target->disp_name();

    int damage_dealt = target->deal_damage( z, bodypart_id( "torso" ), damage ).total_damage();
    if( damage_dealt > 0 ) {
        game_message_type msg_type = ( target->world() != nullptr &&
                                       target == target->world()->primary_character() ) ?
                                     m_bad : m_warning;
        target->add_msg_player_or_npc( msg_type,
                                       _( "The %1$s impales your chest for %2$d damage!" ),
                                       _( "The %1$s impales <npcname>'s chest for %2$d damage!" ),
                                       z->name(), damage_dealt );
    } else {
        target->add_msg_player_or_npc(
            _( "The %1$s attempts to burrow itself into you, but is stopped by your armor!" ),
            _( "The %1$s slashes at <npcname>'s torso, but is stopped by their armor!" ),
            z->name() );
        return true;
    }
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( target->is_dead_state() && ccb::domains::game::is_empty( *rt, &here, target_pos ) &&
        target->made_of_any( Creature::cmat_flesh ) ) {
        const std::string old_name = z->name();
        const bool could_see_z = player_character.sees( here, *z );
        z->allow_upgrade();
        z->try_upgrade( false );
        z->setpos( target_pos );
        const std::string upgrade_name = z->name();
        const bool can_see_z_upgrade = player_character.sees( here, *z );
        if( could_see_z && can_see_z_upgrade ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "The %1$s burrows within %2$s corpse and a %3$s emerges from the remains!" ),
                                      old_name,
                                      target_name, upgrade_name );
        } else if( could_see_z ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "The %1$s burrows within %2$s corpse!" ), old_name, target_name );
        } else if( can_see_z_upgrade ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "A %1$s emerges from %2$s corpse!" ), upgrade_name, target_name );
        }
    }
    return true;
}
