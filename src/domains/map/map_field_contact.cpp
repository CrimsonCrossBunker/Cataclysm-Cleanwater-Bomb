#include <algorithm>
#include <array>
#include <list>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/itype.h"
#include "domains/map/map_field.h"
#include "sim/world/world_runtime.h"
#include "sim/map/field_rule_registry.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

#include "domains/map/map_field_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_teargas( "teargas" );
static const flag_id json_flag_GAS_PROOF( "GAS_PROOF" );
static const json_character_flag json_flag_HEATSINK( "HEATSINK" );
static const json_character_flag json_flag_HEAT_IMMUNE( "HEAT_IMMUNE" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );
static const species_id species_FUNGUS( "FUNGUS" );
static const trait_id trait_ACIDPROOF( "ACIDPROOF" );
static const trait_id trait_GASTROPOD_FOOT( "GASTROPOD_FOOT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_M_SKIN2( "M_SKIN2" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_THRESH_INSECT( "THRESH_INSECT" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_THRESH_SPIDER( "THRESH_SPIDER" );

using namespace map_field_processing;

namespace
{
void char_field_acid( map &here, Character &you, field_entry &cur, bool /*inside*/,
                      bool & /*skip_rest*/ )
{
    if( you.body_state().in_vehicle || you.has_trait( trait_ACIDPROOF ) ) {
        return;
    }
    int total_damage = 0;
    const bool on_ground = you.is_on_ground();
    if( !on_ground ) {
        for( const bodypart_id &bp : you.get_ground_contact_bodyparts() ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bp, 2 );
        }
    } else {
        for( const bodypart_id &bp : you.get_ground_contact_bodyparts( true ) ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bp, 2 );
        }
        total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "torso" ), 2 );
        if( ( !ccb::domains::character::has_two_arms_lifting( you ) &&
              ccb::sim::random::chance( you.world(),  4 ) ) || ccb::sim::random::chance( you.world(),  2 ) ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "arm_l" ), 1 );
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "arm_r" ), 1 );
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "head" ), 1 );
        }
    }
    if( on_ground && total_damage > 0 ) {
        you.add_msg_player_or_npc( m_bad, _( "The acid burns your body!" ),
                                   _( "The acid burns <npcname>'s body!" ) );
    } else if( total_damage > 0 ) {
        const std::vector<bodypart_id> bps = you.get_ground_contact_bodyparts();
        you.add_msg_player_or_npc( m_bad,
                                   string_format( _( "The acid burns your %s!" ), you.string_for_ground_contact_bodyparts( bps ) ),
                                   string_format( _( "The acid burns <npcname>'s %s!" ),
                                           you.string_for_ground_contact_bodyparts( bps ) ) );
    } else if( on_ground ) {
        you.add_msg_if_player( m_warning, _( "You're lying in a pool of acid!" ) );
    } else if( !you.is_immune_field( fd_acid ) ) {
        you.add_msg_if_player( m_warning, _( "You're standing in a pool of acid!" ) );
    }
    you.check_dead_state( &here );
}

void char_field_sap( map &here, Character &you, field_entry &cur, bool /*inside*/,
                     bool & /*skip_rest*/ )
{
    if( !you.body_state().in_vehicle ) {
        ccb::domains::maps::mod_field_intensity( here, you.pos_bub( here ),
                cur.get_field_type(), -1 );
    }
}

void char_field_sludge( map & /*here*/, Character &you, field_entry &cur, bool /*inside*/,
                        bool & /*skip_rest*/ )
{
    if( !you.has_trait( trait_GASTROPOD_FOOT ) && !you.body_state().in_vehicle ) {
        you.add_msg_if_player( m_bad, _( "The sludge is thick and sticky.  You struggle to pull free." ) );
        you.mod_moves( -cur.get_field_intensity() * 300 );
        cur.set_field_intensity( 0 );
    }
}

void char_field_fire( map &here, Character &you, field_entry &cur, bool inside, bool &skip_rest )
{
    if( you.has_flag( json_flag_HEATSINK ) || you.has_flag( json_flag_HEAT_IMMUNE ) ) {
        return;
    }
    const int raw_intensity = cur.get_field_intensity();
    const int adjusted_intensity = ccb::sim::map::FireBurnPlan::character_fire_intensity(
                                       raw_intensity, you.body_state().in_vehicle, inside );
    if( raw_intensity == 1 || ( raw_intensity == 2 &&
                                !ccb::sim::random::chance( you.world(),  10 ) ) ) {
        skip_rest = true;
        return;
    }
    if( adjusted_intensity < 1 ) {
        return;
    }
    static const std::array<std::string, 4> player_burn_msg = { {
            translate_marker( "You burn your legs and feet!" ),
            translate_marker( "You're burning up!" ),
            translate_marker( "You're set ablaze!" ),
            translate_marker( "Your whole body is burning!" )
        }
    };
    static const std::array<std::string, 4> npc_burn_msg = { {
            translate_marker( "<npcname> burns their legs and feet!" ),
            translate_marker( "<npcname> is burning up!" ),
            translate_marker( "<npcname> is set ablaze!" ),
            translate_marker( "<npcname>s whole body is burning!" )
        }
    };
    static const std::array<std::string, 4> player_warn_msg = { {
            translate_marker( "You're standing in a fire!" ),
            translate_marker( "You're waist-deep in a fire!" ),
            translate_marker( "You're surrounded by raging fire!" ),
            translate_marker( "You're lying in fire!" )
        }
    };

    const int burn_min = adjusted_intensity;
    const int burn_max = 3 * adjusted_intensity + 3;
    std::list<bodypart_id> parts_burned;
    int msg_num = adjusted_intensity - 1;
    if( !you.is_on_ground() ) {
        switch( adjusted_intensity ) {
            case 3:
                parts_burned.emplace_back( "hand_l" );
                parts_burned.emplace_back( "hand_r" );
                parts_burned.emplace_back( "arm_l" );
                parts_burned.emplace_back( "arm_r" );
                [[fallthrough]];
            case 2:
                parts_burned.emplace_back( "torso" );
                [[fallthrough]];
            case 1:
                parts_burned.emplace_back( "foot_l" );
                parts_burned.emplace_back( "foot_r" );
                parts_burned.emplace_back( "leg_l" );
                parts_burned.emplace_back( "leg_r" );
        }
    } else {
        msg_num = 3;
        const std::vector<bodypart_id> all_parts = you.get_all_body_parts();
        parts_burned.assign( all_parts.begin(), all_parts.end() );
    }

    int total_damage = 0;
    for( const bodypart_id &part_burned : parts_burned ) {
        const dealt_damage_instance dealt = you.deal_damage( cur.get_causer( you.world() ), part_burned,
                                            damage_instance( damage_heat, ccb::sim::random::range( you.world(),  burn_min, burn_max ) ) );
        total_damage += dealt.type_damage( damage_heat );
    }
    if( total_damage > 0 ) {
        you.add_msg_player_or_npc( m_bad, _( player_burn_msg[msg_num] ), _( npc_burn_msg[msg_num] ) );
    } else {
        you.add_msg_if_player( m_warning, _( player_warn_msg[msg_num] ) );
    }
    you.check_dead_state( &here );
}

void char_field_tear_gas( map & /*here*/, Character &you, field_entry &cur, bool inside,
                          bool & /*skip_rest*/ )
{
    if( ( cur.get_field_intensity() > 1 || !ccb::sim::random::chance( you.world(),  3 ) ) &&
        ( !inside || ccb::sim::random::chance( you.world(),  3 ) ) ) {
        you.add_env_effect( effect_teargas, bodypart_id( "mouth" ), 5, 20_seconds );
    }
    if( cur.get_field_intensity() > 1 && ( !inside || ccb::sim::random::chance( you.world(),  3 ) ) ) {
        you.add_env_effect( effect_blind, bodypart_id( "eyes" ), cur.get_field_intensity() * 2,
                            10_seconds );
    }
}

void char_field_fungal_haze( map & /*here*/, Character &you, field_entry & /*cur*/, bool inside,
                             bool & /*skip_rest*/ )
{
    if( !you.has_trait( trait_M_IMMUNE ) && ( !inside ||
            ccb::sim::random::chance( you.world(),  4 ) ) ) {
        you.add_env_effect( effect_fungus, bodypart_id( "mouth" ), 4, 10_minutes, true );
        you.add_env_effect( effect_fungus, bodypart_id( "eyes" ), 4, 10_minutes, true );
    }
}

void char_field_flame_burst( map &here, Character &you, field_entry & /*cur*/, bool inside,
                             bool & /*skip_rest*/ )
{
    if( inside ) {
        return;
    }
    if( !you.has_flag( json_flag_HEATSINK ) ) {
        you.add_msg_player_or_npc( m_bad, _( "You're torched by flames!" ),
                                   _( "<npcname> is torched by flames!" ) );
        you.deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  2, 6 ) ) );
        you.deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  2, 6 ) ) );
        you.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  4, 9 ) ) );
        you.check_dead_state( &here );
    } else {
        you.add_msg_player_or_npc( _( "These flames do not burn you." ),
                                   _( "Those flames do not burn <npcname>." ) );
    }
}

void char_field_electricity( map & /*here*/, Character &you, field_entry &cur, bool /*inside*/,
                             bool & /*skip_rest*/ )
{
    if( cur.get_field_intensity() <= 0 || you.is_elec_immune() ||
        you.body_state().in_vehicle ) {
        return;
    }
    const bodypart_id &main_part = bodypart_id( "torso" );
    const int dmg = std::max( 1, ccb::sim::random::range( you.world(),  cur.get_field_intensity() / 2,
                              cur.get_field_intensity() ) );
    const int main_part_damage = you.deal_damage( nullptr, main_part,
                                 damage_instance( damage_electric, dmg ) ).total_damage();
    if( main_part_damage > 0 ) {
        for( const bodypart_id &bp : you.get_all_body_parts( get_body_part_flags::only_main ) ) {
            if( bp != main_part ) {
                you.apply_damage( nullptr, bp, dmg, true );
            }
        }
    } else {
        you.add_msg_player_or_npc( _( "The electric cloud doesn't affect you." ),
                                   _( "The electric cloud doesn't seem to affect <npcname>." ) );
    }
}

void char_field_fatigue( map & /*here*/, Character &you, field_entry &cur, bool /*inside*/,
                         bool & /*skip_rest*/ )
{
    if( !you.body_state().in_vehicle &&
        ccb::sim::random::range( you.world(),  0, 2 ) < cur.get_field_intensity() &&
        ( you.world() != nullptr && you.world()->controls() != nullptr ?
          you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        you.add_msg_if_player( m_bad, _( "You're violently teleported!" ) );
        you.hurtall( cur.get_field_intensity(), nullptr );
        teleport::teleport_creature( you );
    }
}

void char_field_clear_vent( map & /*here*/, Character & /*you*/, field_entry &cur, bool /*inside*/,
                            bool & /*skip_rest*/ )
{
    cur.set_field_intensity( 0 );
}

void char_field_incendiary( map & /*here*/, Character &you, field_entry &cur, bool /*inside*/,
                            bool & /*skip_rest*/ )
{
    if( you.has_trait( trait_M_SKIN2 ) || you.has_trait( trait_M_SKIN3 ) ||
        cur.get_field_intensity() == 1 ) {
        you.add_msg_player_or_npc( m_bad, _( "The incendiary burns you!" ),
                                   _( "The incendiary burns <npcname>!" ) );
        you.hurtall( ccb::sim::random::range( you.world(),  1, 3 ), nullptr );
    } else {
        you.add_msg_player_or_npc( m_bad, _( "The incendiary melts into your skin!" ),
                                   _( "The incendiary melts into <npcname>s skin!" ) );
        you.add_effect( effect_onfire, 8_turns, bodypart_id( "torso" ) );
        you.hurtall( ccb::sim::random::range( you.world(),  2, 6 ), nullptr );
    }
}

void char_field_bio_gas( map & /*here*/, Character &you, field_entry &cur, bool inside,
                         bool & /*skip_rest*/ )
{
    if( inside ) {
        return;
    }
    if( you.worn_with_flag( json_flag_GAS_PROOF ) &&
        you.get_env_resist( bodypart_id( "mouth" ) ) >= 15 &&
        you.get_env_resist( bodypart_id( "eyes" ) ) >= 15 ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    const field_type_id ft = cur.get_field_type();
    bool inhaled = you.add_env_effect( effect_poison, bodypart_id( "mouth" ), 5,
                                       intensity * 1_minutes );
    if( you.has_trait( trait_THRESH_MYCUS ) || you.has_trait( trait_THRESH_MARLOSS ) ||
        ( ft == fd_insecticidal_gas &&
          ( you.has_trait( trait_THRESH_INSECT ) || you.has_trait( trait_THRESH_SPIDER ) ) ) ) {
        inhaled |= you.add_env_effect( effect_badpoison, bodypart_id( "mouth" ), 5,
                                       intensity * 1_minutes );
        you.hurtall( ccb::sim::random::range( you.world(),  intensity, intensity * 2 ), nullptr );
        you.add_msg_if_player( m_bad, _( "The %s burns your skin." ), cur.name() );
    }
    if( inhaled ) {
        you.add_msg_if_player( m_bad, _( "The %s makes you feel sick." ), cur.name() );
    }
}

void mon_field_acid( map &here, monster &z, field_entry &cur, int & /*dam*/,
                     bool & /*early_return*/ )
{
    if( !z.flies() ) {
        const int d = ccb::sim::random::range( here.world(),  cur.get_field_intensity(),
                                               cur.get_field_intensity() * 3 );
        z.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_acid, d ) );
        z.check_dead_state( &here );
    }
}

void mon_field_sap( map &here, monster &z, field_entry &cur, int & /*dam*/,
                    bool & /*early_return*/ )
{
    z.mod_moves( -cur.get_field_intensity() * 5 );
    ccb::domains::maps::mod_field_intensity( here, here.get_bub( z.pos_abs() ),
            cur.get_field_type(), -1 );
}

void mon_field_sludge( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                       bool & /*early_return*/ )
{
    if( !z.digs() && !z.flies() && !z.has_flag( mon_flag_SLUDGEPROOF ) ) {
        z.mod_moves( -cur.get_field_intensity() * 300 );
        cur.set_field_intensity( 0 );
    }
}

int mon_fire_material_base( const monster &z, const int flammable_bonus,
                            const int flameres_penalty )
{
    int dam = 0;
    if( z.made_of_any( Creature::cmat_flesh ) ) {
        dam += 3;
    }
    if( z.made_of( material_veggy ) ) {
        dam += 12;
    }
    if( z.made_of( phase_id::LIQUID ) || z.made_of_any( Creature::cmat_flammable ) ) {
        dam += flammable_bonus;
    }
    if( z.made_of_any( Creature::cmat_flameres ) ) {
        dam += flameres_penalty;
    }
    return dam;
}

void mon_field_fire( map & /*here*/, monster &z, field_entry &cur, int &dam, bool &early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 20, -20 );
    if( z.flies() ) {
        dam -= 15;
    }
    dam -= z.get_armor_type( damage_heat, bodypart_id( "torso" ) );
    const int intensity = cur.get_field_intensity();
    if( intensity == 1 ) {
        dam += ccb::sim::random::range( z.world(),  2, 6 );
    } else if( intensity == 2 ) {
        dam += ccb::sim::random::range( z.world(),  6, 12 );
        if( !z.flies() ) {
            z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
            if( dam > 0 ) {
                z.add_effect( effect_onfire, 1_turns * ccb::sim::random::range( z.world(),  dam / 2, dam * 2 ) );
            }
        }
    } else if( intensity == 3 ) {
        dam += ccb::sim::random::range( z.world(),  10, 20 );
        if( !z.flies() || ccb::sim::random::chance( z.world(),  3 ) ) {
            z.mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
            if( dam > 0 ) {
                z.add_effect( effect_onfire, 1_turns * ccb::sim::random::range( z.world(),  dam / 2, dam * 2 ) );
            }
        }
    }
}

void mon_field_smoke( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                      bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    if( cur.get_field_intensity() == 3 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.1, 0.2 ) );
    }
    if( z.made_of( material_veggy ) ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) *
                     rng_float( z.world(),  0.01, cur.get_field_intensity() * 0.12 ) );
    }
}

void mon_field_tear_gas( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                         bool & /*early_return*/ )
{
    if( !z.made_of_any( Creature::cmat_fleshnveg ) || z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    if( intensity == 3 ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  1_minutes, 2_minutes ) );
    } else if( intensity == 2 ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  5_turns, 10_turns ) );
    } else {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  1_turns, 5_turns ) );
    }
    if( z.has_flag( mon_flag_SEES ) ) {
        z.add_effect( effect_blind, intensity * 8_turns );
    }
}

void mon_field_relax_gas( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                          bool & /*early_return*/ )
{
    if( z.made_of_any( Creature::cmat_fleshnveg ) && !z.has_flag( mon_flag_NO_BREATHE ) ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),
                      cur.get_field_intensity() * 4_turns,
                      cur.get_field_intensity() * 8_turns ) );
    }
}

void mon_field_dazzling( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                         bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_SEES ) && !z.has_flag( mon_flag_ELECTRONIC ) ) {
        z.add_effect( effect_blind, cur.get_field_intensity() * 12_turns );
        z.add_effect( effect_stunned, cur.get_field_intensity() * ccb::sim::random::range( z.world(),
                      5_turns, 12_turns ) );
    }
}

void mon_field_toxic_gas( map & /*here*/, monster &z, field_entry &cur, int &dam,
                          bool & /*early_return*/ )
{
    if( !z.has_flag( mon_flag_NO_BREATHE ) ) {
        dam += cur.get_field_intensity();
        z.mod_moves( -cur.get_field_intensity() );
    }
}

void mon_field_nuke_gas( map & /*here*/, monster &z, field_entry &cur, int &dam,
                         bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    if( intensity == 3 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.6, 1.2 ) );
        dam += ccb::sim::random::range( z.world(),  30, 50 );
    } else if( intensity == 2 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.2, 0.5 ) );
        dam += ccb::sim::random::range( z.world(),  10, 25 );
    } else {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.0, 0.15 ) );
        dam += ccb::sim::random::range( z.world(),  0, 12 );
    }
    if( z.made_of( material_veggy ) ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) *
                     rng_float( z.world(),  intensity * 0.05, intensity * 0.12 ) );
        dam *= intensity;
    }
}

void mon_field_flame_burst( map & /*here*/, monster &z, field_entry & /*cur*/, int &dam,
                            bool &early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 50, -25 ) + ccb::sim::random::range( z.world(),  0, 8 );
    z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
}

void mon_field_electricity( map & /*here*/, monster &z, field_entry &cur, int & /*dam*/,
                            bool & /*early_return*/ )
{
    const int field_dmg = std::max( 1, ccb::sim::random::range( z.world(),
                                    cur.get_field_intensity() / 2,
                                    cur.get_field_intensity() ) );
    z.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_electric, field_dmg ) );
}

void mon_field_fatigue( map & /*here*/, monster &z, field_entry &cur, int &dam,
                        bool & /*early_return*/ )
{
    if( ccb::sim::random::range( z.world(),  0, 2 ) < cur.get_field_intensity() ) {
        dam += cur.get_field_intensity();
        teleport::teleport_creature( z );
    }
}

void mon_field_incendiary( map & /*here*/, monster &z, field_entry &cur, int &dam,
                           bool &early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 20, -5 );
    const int intensity = cur.get_field_intensity();
    if( intensity == 1 ) {
        dam += ccb::sim::random::range( z.world(),  2, 6 );
    } else if( intensity == 2 ) {
        dam += ccb::sim::random::range( z.world(),  6, 12 );
        z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
        if( !z.made_of( phase_id::LIQUID ) && !z.made_of_any( Creature::cmat_flameres ) ) {
            z.add_effect( effect_onfire, ccb::sim::random::range( z.world(),  8_turns, 12_turns ) );
        }
    } else if( intensity == 3 ) {
        dam += ccb::sim::random::range( z.world(),  10, 20 );
        z.mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
        if( !z.made_of( phase_id::LIQUID ) && !z.made_of_any( Creature::cmat_flameres ) ) {
            z.add_effect( effect_onfire, ccb::sim::random::range( z.world(),  12_turns, 16_turns ) );
        }
    }
}

void mon_field_fungal_haze( map & /*here*/, monster &z, field_entry &cur, int &dam,
                            bool & /*early_return*/ )
{
    if( !z.type->in_species( species_FUNGUS ) &&
        !z.type->has_flag( mon_flag_NO_BREATHE ) && !ccb::domains::creatures::make_fungus( z ) ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  0, 10 * intensity );
    }
}

void mon_field_fungicidal_gas( map & /*here*/, monster &z, field_entry &cur, int &dam,
                               bool & /*early_return*/ )
{
    if( z.type->in_species( species_FUNGUS ) ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  4, 7 * intensity );
    }
}

void mon_field_insecticidal_gas( map & /*here*/, monster &z, field_entry &cur, int &dam,
                                 bool & /*early_return*/ )
{
    if( z.made_of( material_iflesh ) && !z.has_flag( mon_flag_INSECTICIDEPROOF ) ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  4, 7 * intensity );
    }
}

} // namespace

const ccb::sim::map::FieldRuleRegistry &map_field_processing::contact_field_registry()
{
    static const ccb::sim::map::FieldRuleRegistry reg = []() {
        using ccb::sim::map::FieldRulePhase;
        using char_fn_t = void ( * )( map &, Character &, field_entry &, bool, bool & );
        using mon_fn_t = void ( * )( map &, monster &, field_entry &, int &, bool & );
        static constexpr std::array<std::pair<const char *, char_fn_t>, 14> char_rows = {{
                { "fd_acid", &char_field_acid },
                { "fd_sap", &char_field_sap },
                { "fd_sludge", &char_field_sludge },
                { "fd_fire", &char_field_fire },
                { "fd_tear_gas", &char_field_tear_gas },
                { "fd_fungal_haze", &char_field_fungal_haze },
                { "fd_flame_burst", &char_field_flame_burst },
                { "fd_electricity", &char_field_electricity },
                { "fd_fatigue", &char_field_fatigue },
                { "fd_shock_vent", &char_field_clear_vent },
                { "fd_acid_vent", &char_field_clear_vent },
                { "fd_incendiary", &char_field_incendiary },
                { "fd_fungicidal_gas", &char_field_bio_gas },
                { "fd_insecticidal_gas", &char_field_bio_gas },
            }
        };
        static constexpr std::array<std::pair<const char *, mon_fn_t>, 17> mon_rows = {{
                { "fd_acid", &mon_field_acid },
                { "fd_sap", &mon_field_sap },
                { "fd_sludge", &mon_field_sludge },
                { "fd_fire", &mon_field_fire },
                { "fd_smoke", &mon_field_smoke },
                { "fd_tear_gas", &mon_field_tear_gas },
                { "fd_relax_gas", &mon_field_relax_gas },
                { "fd_dazzling", &mon_field_dazzling },
                { "fd_toxic_gas", &mon_field_toxic_gas },
                { "fd_nuke_gas", &mon_field_nuke_gas },
                { "fd_flame_burst", &mon_field_flame_burst },
                { "fd_electricity", &mon_field_electricity },
                { "fd_fatigue", &mon_field_fatigue },
                { "fd_incendiary", &mon_field_incendiary },
                { "fd_fungal_haze", &mon_field_fungal_haze },
                { "fd_fungicidal_gas", &mon_field_fungicidal_gas },
                { "fd_insecticidal_gas", &mon_field_insecticidal_gas },
            }
        };
        ccb::sim::map::FieldRuleRegistry r;
        for( const auto &row : char_rows ) {
            r.register_rule( row.first, FieldRulePhase::character_contact, [fn = row.second]( void *raw ) {
                auto &c = *static_cast<char_field_contact_ctx *>( raw );
                fn( c.here, c.you, c.cur, c.inside, c.skip_rest );
            } );
        }
        for( const auto &row : mon_rows ) {
            r.register_rule( row.first, FieldRulePhase::monster_contact, [fn = row.second]( void *raw ) {
                auto &c = *static_cast<mon_field_contact_ctx *>( raw );
                fn( c.here, c.z, c.cur, c.dam, c.early_return );
            } );
        }
        return r;
    }
    ();
    return reg;
}

