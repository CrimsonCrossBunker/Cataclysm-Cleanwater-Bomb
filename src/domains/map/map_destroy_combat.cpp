#include "map_internal.h"
#include "domains/vehicles/vehicle_collision.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"
static const ammo_effect_str_id ammo_effect_IGNITE( "IGNITE" );
static const ammo_effect_str_id ammo_effect_INCENDIARY( "INCENDIARY" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_crushed( "crushed" );
static const ter_str_id ter_t_bars( "t_bars" );
static const ter_str_id ter_t_card_industrial( "t_card_industrial" );
static const ter_str_id ter_t_card_military( "t_card_military" );
static const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
static const ter_str_id ter_t_card_science( "t_card_science" );
static const ter_str_id ter_t_door_b( "t_door_b" );
static const ter_str_id ter_t_door_bar_c( "t_door_bar_c" );
static const ter_str_id ter_t_door_bar_locked( "t_door_bar_locked" );
static const ter_str_id ter_t_door_bar_o( "t_door_bar_o" );
static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_frame( "t_door_frame" );
static const ter_str_id ter_t_door_locked( "t_door_locked" );
static const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );
static const ter_str_id ter_t_door_locked_peep( "t_door_locked_peep" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_floor_wax( "t_floor_wax" );
static const ter_str_id ter_t_gas_pump( "t_gas_pump" );
static const ter_str_id ter_t_gas_pump_smashed( "t_gas_pump_smashed" );
static const ter_str_id ter_t_reb_cage( "t_reb_cage" );
static const ter_str_id ter_t_vat( "t_vat" );
static const ter_str_id ter_t_wall_glass( "t_wall_glass" );
static const ter_str_id ter_t_wall_glass_alarm( "t_wall_glass_alarm" );
static const ter_str_id ter_t_wax( "t_wax" );
static const ter_str_id ter_t_window( "t_window" );
static const ter_str_id ter_t_window_alarm( "t_window_alarm" );
static const ter_str_id ter_t_window_empty( "t_window_empty" );
static const ter_str_id ter_t_window_no_curtains( "t_window_no_curtains" );


void ccb::domains::maps::destroy( map &map_self,  const tripoint_bub_ms &p, const bool silent )
{
    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    while( count <= 25 && ccb::domains::maps::bash( map_self,  p, 999, silent, true ).success ) {
        count++;
    }
    ccb::domains::maps::clear_original_terrain_at( map_self,  p );
}


void ccb::domains::maps::destroy_furn( map &map_self,  const tripoint_bub_ms &p, const bool silent )
{
    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    while( count <= 25 && map_self.furn( p ) != furn_str_id::NULL_ID() &&
           ccb::domains::maps::bash( map_self,  p, 999, silent, true ).success ) {
        count++;
    }

    ccb::domains::maps::clear_original_terrain_at( map_self,  p );
}


void map::destroy_vehicle( const tripoint_bub_ms &p, const bool silent )
{
    if( !veh_at( p ) ) {
        return;
    }

    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    bash_params bsh{
        {{{damage_bash, 999}}}, silent, true, false, static_cast<float>( rng_float( world(),  0, 1.0f ) ), false, false, false, false
    };
    while( count <= 25 && veh_at( p ) ) {
        ccb::domains::maps::bash_vehicle( *this,  p, bsh );
        count++;
    }
}


void ccb::domains::maps::batter( map &map_self,  const tripoint_bub_ms &p, int power, int tries,
                                 const bool silent )
{
    int count = 0;
    while( count < tries && ccb::domains::maps::bash( map_self,  p, power, silent ).success ) {
        count++;
    }
}


void ccb::domains::maps::crush( map &map_self,  const tripoint_bub_ms &p )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    Character *crushed_player = creatures != nullptr ? creatures->creature_at<Character>
                                ( map_self.get_abs( p ) ) :
                                nullptr;

    if( crushed_player != nullptr ) {
        bool player_inside = false;
        if( crushed_player->body_state().in_vehicle ) {
            const optional_vpart_position vp = map_self.veh_at( p );
            player_inside = vp && vp->is_inside();
        }
        // FIXME: Hardcoded damage types
        if( !player_inside ) { //If there's a player at p and he's not in a covered vehicle...
            //This is the roof coming down on top of us, no chance to dodge
            crushed_player->add_msg_player_or_npc( m_bad, _( "You are crushed by the falling debris!" ),
                                                   _( "<npcname> is crushed by the falling debris!" ) );
            // TODO: Make this depend on the ceiling material
            const int dam = ccb::sim::random::range( map_self.world(),  0, 40 );
            // Torso and head take the brunt of the blow
            crushed_player->deal_damage( nullptr, bodypart_id( "head" ), damage_instance( damage_bash,
                                         dam * .25 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash,
                                         dam * .45 ) );
            // Legs take the next most through transferred force
            crushed_player->deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash,
                                         dam * .10 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash,
                                         dam * .10 ) );
            // Arms take the least
            crushed_player->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_bash,
                                         dam * .05 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_bash,
                                         dam * .05 ) );

            // Pin whoever got hit
            crushed_player->add_effect( effect_crushed, 1_turns, true );
            crushed_player->check_dead_state( ( &map_self ) );
        }
    }

    if( monster *const monhit = creatures != nullptr ? creatures->creature_at<monster>( p ) :
                                nullptr ) {
        // 25 ~= 60 * .45 (torso)
        monhit->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash,
                             ccb::sim::random::range( map_self.world(),  0,
                                     25 ) ) );

        // Pin whoever got hit
        monhit->add_effect( effect_crushed, 1_turns, true );
        monhit->check_dead_state( ( &map_self ) );
    }

    if( const optional_vpart_position vp = map_self.veh_at( p ) ) {
        // Arbitrary number is better than collapsing house roof crushing APCs
        ccb::domains::vehicles::collision::damage( vp->vehicle(),  map_self, vp->part_index(),
                ccb::sim::random::range( map_self.world(),  100, 1000 ), damage_bash, false );
    }
}


namespace
{

bool shoot_furn_or_ter( map &map_self, const tripoint_bub_ms &p, const map_data_common_t &data,
                        const float initial_damage, float &dam, const bool hit_items,
                        const bool laser, const bool incendiary, const bool ignite )
{
    const map_shoot_info &shoot = *data.shoot;
    bool destroyed = false;

    if( hit_items || ccb::sim::random::ratio( map_self.world(),  shoot.chance_to_hit, 100 ) ) {
        if( laser ) {
            dam -= ccb::sim::random::range( map_self.world(),  shoot.reduce_dmg_min_laser,
                                            shoot.reduce_dmg_max_laser );
        } else {
            dam -= ccb::sim::random::range( map_self.world(),  shoot.reduce_dmg_min, shoot.reduce_dmg_max );
        }
        if( !laser || !shoot.no_laser_destroy ) {
            const int min_damage = static_cast<int>( initial_damage ) - shoot.destroy_dmg_min;
            const int max_damage = shoot.destroy_dmg_max - shoot.destroy_dmg_min;
            if( ccb::sim::random::ratio( map_self.world(),  min_damage, max_damage ) ) {
                bash_params bsh{ {}, false, true, false, 0.0, false, false, false, false };
                ccb::domains::maps::bash_ter_furn( map_self, p, bsh );
                destroyed = true;
            }
        }
        if( dam <= 0 ) {
            const viewer *const player_view = map_self.world() != nullptr ? map_self.world()->player_view() :
                                              nullptr;
            if( player_view != nullptr && player_view->sees( map_self, p ) ) {
                ccb::sim::messages::push( map_self.world(),  _( "The shot is stopped by the %s!" ), data.name() );
            }
        }
        if( data.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
            if( incendiary && ccb::sim::random::ratio( map_self.world(),  initial_damage, 100 ) ) {
                map_self.add_field( p, fd_fire, 1 );
            }
            if( ignite ) {
                map_self.add_field( p, fd_fire, 1 );
            }
        }
        if( !destroyed && data.has_flag( ter_furn_flag::TFLAG_ALARMED ) ) {
            sounds::sound( map_self.world(), p, 40, sounds::sound_t::alarm,
                           _( "an alarm go off!" ), false, "environment", "alarm" );
        }
        return true;
    }
    return false;
}

void apply_shoot_trails_and_fields( map &map_self, const tripoint_bub_ms &p,
                                    const projectile &proj, const bool incendiary, float &dam )
{
    for( const ammo_effect_str_id &ae_str : proj.proj_effects ) {
        for( const trail_field_effect &trail : ae_str.obj().trail_field_types ) {
            if( !trail.field_type.is_null() &&
                ccb::sim::random::ratio( map_self.world(),  trail.chance, 100 ) ) {
                map_self.add_field( p, trail.field_type, ccb::sim::random::range( map_self.world(),
                                    trail.intensity_min, trail.intensity_max ) );
            }
        }
    }

    field &fields_there = map_self.field_at( p );
    if( fields_there.field_count() > 0 ) {
        field fields_copy = fields_there;
        for( const std::pair<const field_type_id, field_entry> &fd : fields_copy ) {
            const std::optional<map_fd_bash_info> &bash_info = fd.first->bash_info;
            if( bash_info && bash_info->str_min > 0 && !fd.first->indestructible ) {
                if( incendiary ) {
                    map_self.add_field( p, fd_fire, fd.second.get_field_intensity() - 1 );
                } else if( dam > 5 + fd.second.get_field_intensity() * 5 &&
                           ccb::sim::random::chance( map_self.world(),  5 - fd.second.get_field_intensity() ) ) {
                    dam -= ccb::sim::random::range( map_self.world(),  1, 2 + fd.second.get_field_intensity() * 2 );
                    map_self.remove_field( p, fd.first );
                }
            }
        }
    }
}

} // namespace

double ccb::domains::maps::shoot( map &map_self,  const tripoint_bub_ms &p, projectile &proj,
                                  const bool hit_items )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "Called map::shoot on out-of-bounds tile %s", p.to_string() );
        return 0;
    }
    std::map<damage_type_id, float> dmg_by_type {};
    damage_instance &impact = proj.multishot ? proj.shot_impact : proj.impact;
    for( const damage_unit &dam : impact ) {
        dmg_by_type[dam.type] +=
            dam.amount * dam.damage_multiplier * dam.unconditional_damage_mult +
            dam.res_pen * dam.res_mult * dam.unconditional_res_mult;
    }
    const float initial_damage = std::accumulate( dmg_by_type.begin(), dmg_by_type.end(), 0.0f,
    []( float acc, const std::pair<const damage_type_id, float> &dmg ) {
        return acc + dmg.second;
    } );
    if( initial_damage < 0 ) {
        return 0;
    }
    const damage_type_id &main_damage_type = std::max_element( dmg_by_type.begin(), dmg_by_type.end(),
            []( const std::pair<const damage_type_id, float> &a,
    const std::pair<const damage_type_id, float> &b ) {
        return a.second < b.second;
    } )->first;

    float dam = initial_damage;

    const auto &ammo_effects = proj.proj_effects;
    const bool incendiary = ammo_effects.count( ammo_effect_INCENDIARY );
    const bool ignite = ammo_effects.count( ammo_effect_IGNITE );
    const bool laser = ammo_effects.count( ammo_effect_LASER );
    bool hit_something = false;

    if( const optional_vpart_position vp = map_self.veh_at( p ) ) {
        dam = ccb::domains::vehicles::collision::damage( vp->vehicle(), map_self, vp->part_index(), dam,
                main_damage_type, hit_items );
    } else {
        const furn_id &furniture = map_self.furn( p );
        const ter_id &terrain = map_self.ter( p );
        if( furniture->shoot ) {
            hit_something |= shoot_furn_or_ter( map_self, p, furniture.obj(), initial_damage, dam,
                                                hit_items, laser, incendiary, ignite );
        } else if( terrain->shoot ) {
            hit_something |= shoot_furn_or_ter( map_self, p, terrain.obj(), initial_damage, dam,
                                                hit_items, laser, incendiary, ignite );
        } else if( map_self.impassable( p ) && !ccb::domains::maps::is_transparent( map_self, p ) ) {
            ccb::domains::maps::bash( map_self, p, dam, false );
            dam = 0;
        }
    }
    dam = std::max( 0.0f, dam );

    apply_shoot_trails_and_fields( map_self, p, proj, incendiary, dam );

    double multiplier = 1.0;
    if( dam <= 0 ) {
        impact.clear();
        return 0;
    } else if( dam < initial_damage ) {
        multiplier = dam / static_cast<double>( initial_damage );
    }

    if( hit_items && !hit_something ) {
        std::string damage_message;
        if( ammo_effects.count( ammo_effect_LASER ) ) {
            damage_message = _( "laser beam" );
        } else if( ammo_effects.count( ammo_effect_LIGHTNING ) ) {
            damage_message = _( "bolt of electricity" );
        } else if( ammo_effects.count( ammo_effect_PLASMA ) ) {
            damage_message = _( "bolt of plasma" );
        } else {
            damage_message = _( "flying projectile" );
        }
        ccb::domains::maps::smash_items( map_self, p, dam / 3, damage_message );
    }
    return multiplier;
}


bool ccb::domains::maps::hit_with_acid( map &map_self,  const tripoint_bub_ms &p )
{
    if( map_self.passable( p ) ) {
        return false;    // Didn't hit the tile!
    }
    const ter_id &t = map_self.ter( p );
    if( t == ter_t_wall_glass || t == ter_t_wall_glass_alarm ||
        t == ter_t_vat ) {
        map_self.ter_set( p, ter_t_floor );
    } else if( t == ter_t_door_c || t == ter_t_door_locked || t == ter_t_door_locked_peep ||
               t == ter_t_door_locked_alarm ) {
        if( ccb::sim::random::chance( map_self.world(),  3 ) ) {
            map_self.ter_set( p, ter_t_door_b );
        }
    } else if( t == ter_t_door_bar_c || t == ter_t_door_bar_o || t == ter_t_door_bar_locked ||
               t == ter_t_bars ||
               t == ter_t_reb_cage ) {
        map_self.ter_set( p, ter_t_floor );
        add_msg_if_player_sees( map_self.world(), p, m_warning, _( "The metal bars melt!" ) );
    } else if( t == ter_t_door_b ) {
        if( ccb::sim::random::chance( map_self.world(),  4 ) ) {
            map_self.ter_set( p, ter_t_door_frame );
        } else {
            return false;
        }
    } else if( t == ter_t_window || t == ter_t_window_alarm || t == ter_t_window_no_curtains ) {
        map_self.ter_set( p, ter_t_window_empty );
    } else if( t == ter_t_wax ) {
        map_self.ter_set( p, ter_t_floor_wax );
    } else if( t == ter_t_gas_pump || t == ter_t_gas_pump_smashed ) {
        return false;
    } else if( t == ter_t_card_science || t == ter_t_card_military || t == ter_t_card_industrial ) {
        map_self.ter_set( p, ter_t_card_reader_broken );
    }
    return true;
}


// returns true if terrain stops fire
bool ccb::domains::maps::hit_with_fire( map &map_self,  const tripoint_bub_ms &p )
{
    if( map_self.passable( p ) ) {
        return false;    // Didn't hit the tile!
    }

    // non passable but flammable terrain, set it on fire
    if( map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
        map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ) {
        map_self.add_field( p, fd_fire, 3 );
    }
    return true;
}
