#include "domains/map/trap.h" // IWYU pragma: associated

#include <cmath>
#include <string>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/systems/trapfunc_internal.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/player_control.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/game/viewer.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"


static const bionic_id bio_shock_absorber( "bio_shock_absorber" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_pure( "pure" );
static const efftype_id effect_ridden( "ridden" );
static const itype_id itype_bullwhip( "bullwhip" );
static const itype_id itype_grapnel( "grapnel" );
static const itype_id itype_rope_30( "rope_30" );
static const material_id material_kevlar( "kevlar" );
static const material_id material_steel( "steel" );
static const material_id material_stone( "stone" );
static const material_id material_veggy( "veggy" );
static const skill_id skill_throw( "throw" );
static const trap_str_id tr_pit( "tr_pit" );

// Don't ask NPCs - they always want to do the first thing that comes to their minds
static bool query_for_item( const Character *pl, const itype_id &itemname, const char *que )
{
    return pl->has_amount( itemname, 1 ) &&
           ( pl->world() == nullptr || pl != &pl->world()->u() ||
             ccb::sim::prompts::confirm_gameplay_yn(
                 "trapfunc::query_for_item", que ) );
}

static tripoint_bub_ms random_neighbor( tripoint_bub_ms center,
                                        const ccb::sim::WorldRuntime *world = nullptr )
{
    center.x() += ccb::sim::random::range( world,  -1, 1 );
    center.y() += ccb::sim::random::range( world,  -1, 1 );
    return center;
}

static bool sinkhole_safety_roll( map &here, Character &you, const itype_id &itemname,
                                  const int diff )
{
    ///\EFFECT_STR increases chance to attach grapnel, bullwhip, or rope when falling into a sinkhole

    ///\EFFECT_DEX increases chance to attach grapnel, bullwhip, or rope when falling into a sinkhole

    ///\EFFECT_THROW increases chance to attach grapnel, bullwhip, or rope when falling into a sinkhole
    const int throwing_skill_level = round( you.get_skill_level( skill_throw ) );
    const int roll = ccb::sim::random::range( you.world(),  throwing_skill_level,
                     throwing_skill_level + you.get_str() + you.get_dex() );
    if( roll < diff ) {
        you.add_msg_if_player( m_bad, _( "You fail to attach it…" ) );
        you.use_amount( itemname, 1 );
        here.spawn_item( random_neighbor( you.pos_bub(), here.world() ), itemname );
        return false;
    }

    std::vector<tripoint_bub_ms> safe;
    for( const tripoint_bub_ms &tmp : here.points_in_radius( you.pos_bub(), 1 ) ) {
        if( here.passable_through( tmp ) && here.tr_at( tmp ) != tr_pit ) {
            safe.push_back( tmp );
        }
    }
    if( safe.empty() ) {
        you.add_msg_if_player( m_bad, _( "There's nowhere to pull yourself to, and you sink!" ) );
        you.use_amount( itemname, 1 );
        here.spawn_item( random_neighbor( you.pos_bub(), here.world() ), itemname );
        return false;
    } else {
        you.add_msg_player_or_npc( m_good, _( "You pull yourself to safety!" ),
                                   _( "<npcname> steps on a sinkhole, but manages to pull themselves to safety." ) );
        you.setpos( here, random_entry( you.world(),  safe ) );
        if( ccb::sim::WorldRuntime *const wr = here.world(); wr != nullptr && &you == &wr->u() ) {
            ccb::domains::game::update_map( *wr, you );
        }

        return true;
    }
}

void Character::on_pit_fall_trap( const tripoint_bub_ms &, const float eff )
{
    if( get_size() == creature_size::tiny ) {
        add_msg_if_player( _( "You are unharmed by the fall." ) );
        return;
    }
    if( ccb::domains::character::can_fly( *this ) ) {
        add_msg_player_or_npc( _( "You spread your wings to slow your fall." ),
                               _( "<npcname> spreads their wings to slow their fall." ) );
    } else if( ccb::domains::character::has_active_bionic( *this, bio_shock_absorber ) ) {
        add_msg_if_player( m_info,
                           _( "You hit the ground hard, but your grav chute handles the impact admirably!" ) );
    } else {
        int dodge = get_dodge();
        ///\EFFECT_DODGE reduces damage taken falling into a pit
        int damage = eff * ccb::sim::random::range( world(),  10, 20 ) - ccb::sim::random::range( world(),
                     dodge, dodge * 5 );
        if( damage > 0 ) {
            add_msg_if_player( m_bad, _( "You hurt yourself!" ) );
            // like the message says \-:
            hurtall( ccb::sim::random::range( world(),  static_cast<int>( damage / 2 ), damage ), this );
            deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash, damage ) );
            deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash, damage ) );
        } else {
            add_msg_if_player( _( "You land nimbly." ) );
        }
    }
}

void Creature::on_pit_fall_trap( const tripoint_bub_ms &, const float eff )
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( world(),  m_bad, _( "Your %s falls into a pit!" ), get_name() );
        if( world() != nullptr && world()->primary_character() != nullptr ) {
            ccb::domains::character::forced_dismount( world()->player() );
        }
    }
    deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash,
                 eff * ccb::sim::random::range( world(),  10, 20 ) ) );
    deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash,
                 eff * ccb::sim::random::range( world(),  10, 20 ) ) );
}

void Character::on_spiked_pit_fall_trap( const tripoint_bub_ms &, const float eff )
{
    if( get_size() == creature_size::tiny ) {
        add_msg_if_player( _( "You land harmlessly between the spikes." ) );
        return;
    }
    int dodge = get_dodge();
    int damage = eff * ccb::sim::random::range( world(),  20, 50 );
    if( ccb::domains::character::can_fly( *this ) ) {
        add_msg_player_or_npc( _( "You spread your wings to slow your fall." ),
                               _( "<npcname> spreads their wings to slow their fall." ) );
    } else if( ccb::domains::character::has_active_bionic( *this, bio_shock_absorber ) ) {
        add_msg_if_player( m_info,
                           _( "You hit the ground hard, but your grav chute handles the impact admirably!" ) );
        ///\EFFECT_DODGE reduces chance of landing on spikes in spiked pit
    } else if( 0 == damage || ccb::sim::random::range( world(),  5, 30 ) < dodge ) {
        add_msg_if_player( _( "You avoid the spikes within." ) );
    } else {
        bodypart_id hit = bodypart_str_id::NULL_ID();
        switch( ccb::sim::random::range( world(),  1, 10 ) ) {
            case  1:
                hit = bodypart_id( "leg_l" );
                break;
            case  2:
                hit = bodypart_id( "leg_r" );
                break;
            case  3:
                hit = bodypart_id( "arm_l" );
                break;
            case  4:
                hit = bodypart_id( "arm_r" );
                break;
            case  5:
            case  6:
            case  7:
            case  8:
            case  9:
            case 10:
                hit = bodypart_id( "torso" );
                break;
        }
        add_msg_if_player( m_bad, _( "The spikes impale your %s!" ),
                           body_part_name_accusative( hit ) );
        dealt_damage_instance dealt_dmg = deal_damage( nullptr, hit, damage_instance( damage_cut,
                                          damage ) );
        try_apply_tetanus_cut( dealt_dmg.type_damage( damage_cut ), 256, 35 );
    }
}

void Creature::on_spiked_pit_fall_trap( const tripoint_bub_ms &, float )
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( world(),  m_bad, _( "Your %s falls into a pit!" ), get_name() );
        if( world() != nullptr && world()->primary_character() != nullptr ) {
            ccb::domains::character::forced_dismount( world()->player() );
        }
    }
    deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_cut,
                 ccb::sim::random::range( world(),  20, 50 ) ) );
}

void Character::on_glass_pit_fall_trap( const tripoint_bub_ms &, const float eff )
{
    if( get_size() == creature_size::tiny ) {
        add_msg_if_player( _( "You land harmlessly atop the shards." ) );
        return;
    }
    int dodge = get_dodge();
    int damage = eff * ccb::sim::random::range( world(),  15, 35 );
    if( ccb::domains::character::can_fly( *this ) ) {
        add_msg_player_or_npc( _( "You spread your wings to slow your fall." ),
                               _( "<npcname> spreads their wings to slow their fall." ) );
    } else if( ccb::domains::character::has_active_bionic( *this, bio_shock_absorber ) ) {
        add_msg_if_player( m_info,
                           _( "You hit the ground hard, but your grav chute handles the impact admirably!" ) );
        ///\EFFECT_DODGE reduces chance of landing on glass in glass pit
    } else if( 0 == damage || ccb::sim::random::range( world(),  5, 30 ) < dodge ) {
        add_msg_if_player( _( "You avoid the glass shards within." ) );
    } else {
        bodypart_id hit = bodypart_str_id::NULL_ID();
        switch( ccb::sim::random::range( world(),  1, 10 ) ) {
            case  1:
                hit = bodypart_id( "leg_l" );
                break;
            case  2:
                hit = bodypart_id( "leg_r" );
                break;
            case  3:
                hit = bodypart_id( "arm_l" );
                break;
            case  4:
                hit = bodypart_id( "arm_r" );
                break;
            case  5:
                hit = bodypart_id( "foot_l" );
                break;
            case  6:
                hit = bodypart_id( "foot_r" );
                break;
            case  7:
            case  8:
            case  9:
            case 10:
                hit = bodypart_id( "torso" );
                break;
        }
        add_msg_if_player( m_bad, _( "The glass shards slash your %s!" ),
                           body_part_name_accusative( hit ) );
        dealt_damage_instance dealt_dmg = deal_damage( nullptr, hit, damage_instance( damage_cut,
                                          damage ) );
        try_apply_tetanus_cut( dealt_dmg.type_damage( damage_cut ), 256, 35 );
    }
}

void Creature::on_glass_pit_fall_trap( const tripoint_bub_ms &, float )
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( world(),  m_bad, _( "Your %s falls into a pit!" ), get_name() );
        if( world() != nullptr && world()->primary_character() != nullptr ) {
            ccb::domains::character::forced_dismount( world()->player() );
        }
    }
    deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_cut,
                 ccb::sim::random::range( world(),  20, 50 ) ) );
}

void Creature::on_lava_trap_burn()
{
    for( const bodypart_id &bp : get_ground_contact_bodyparts( true ) ) {
        deal_damage( nullptr, bp, damage_instance( damage_heat, 20 ) );
    }
    for( const bodypart_id &bp : get_ground_contact_bodyparts() ) {
        deal_damage( nullptr, bp, damage_instance( damage_heat, 20 ) );
    }
}

void monster::on_lava_trap_burn()
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( world(),  m_bad, _( "Your %s is burned by the lava!" ), get_name() );
    }
    // TODO: MATERIALS use fire resistance
    int dam = 30;
    if( made_of_any( Creature::cmat_flesh ) ) {
        dam = 50;
    }
    if( made_of( material_veggy ) ) {
        dam = 80;
    }
    if( made_of( phase_id::LIQUID ) || made_of_any( Creature::cmat_flammable ) ) {
        dam = 200;
    }
    if( made_of( material_stone ) ) {
        dam = 15;
    }
    if( made_of( material_kevlar ) || made_of( material_steel ) ) {
        dam = 5;
    }
    deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_heat, dam ) );
}

Creature::sinkhole_outcome monster::on_sinkhole_trap_escape( map &, const tripoint_bub_ms & )
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( world(),  m_bad, _( "Your %s falls into a sinkhole!" ), get_name() );
        if( world() != nullptr && world()->primary_character() != nullptr ) {
            ccb::domains::character::forced_dismount( world()->player() );
        }
    }
    return sinkhole_outcome::fell;
}

Creature::sinkhole_outcome Character::on_sinkhole_trap_escape( map &here, const tripoint_bub_ms & )
{
    bool success = false;
    if( query_for_item( this, itype_grapnel,
                        _( "You step into a sinkhole!  Throw your grappling hook out to try to catch something?" ) ) ) {
        success = sinkhole_safety_roll( here, *this, itype_grapnel, 6 );
    } else if( query_for_item( this, itype_bullwhip,
                               _( "You step into a sinkhole!  Throw your whip out to try and snag something?" ) ) ) {
        success = sinkhole_safety_roll( here, *this, itype_bullwhip, 8 );
    } else if( query_for_item( this, itype_rope_30,
                               _( "You step into a sinkhole!  Throw your rope out to try to catch something?" ) ) ) {
        success = sinkhole_safety_roll( here, *this, itype_rope_30, 12 );
    }

    add_msg_player_or_npc( m_warning, _( "The sinkhole collapses!" ),
                           _( "A sinkhole under <npcname> collapses!" ) );
    if( success ) {
        return sinkhole_outcome::escaped;
    }
    add_msg_player_or_npc( m_bad, _( "You fall into the sinkhole!" ),
                           _( "<npcname> falls into a sinkhole!" ) );
    return sinkhole_outcome::fell;
}

void Character::on_glow_trap_effect( const tripoint_bub_ms &p )
{
    if( ccb::sim::random::chance( world(),  3 ) ) {
        add_msg_if_player( m_bad, _( "You're bathed in radiation!" ) );
        ccb::domains::character::irradiate( *this, ccb::sim::random::range( world(),  10, 30 ) );
    } else if( ccb::sim::random::chance( world(),  4 ) ) {
        add_msg_if_player( m_bad, _( "A blinding flash strikes you!" ) );
        if( ccb::sim::WorldRuntime *const wr = world() ) {
            explosion_handler::flashbang( *wr, p );
        }
    } else {
        add_msg_if_player( _( "Small flashes surround you." ) );
    }
}

void Creature::on_glow_trap_effect( const tripoint_bub_ms &p )
{
    if( ccb::sim::random::chance( world(),  3 ) ) {
        deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_acid,
                     ccb::sim::random::range( world(),  5, 10 ) ) );
        set_speed_base( get_speed_base() * 0.9 );
    }
    if( has_effect( effect_ridden ) ) {
        if( ccb::sim::random::chance( world(),  3 ) ) {
            ccb::sim::messages::push( world(),  m_bad, _( "You're bathed in radiation!" ) );
            if( world() != nullptr && world()->primary_character() != nullptr ) {
                ccb::domains::character::irradiate( world()->player(), ccb::sim::random::range( world(),  10,
                                                    30 ) );
            }
        } else if( ccb::sim::random::chance( world(),  4 ) ) {
            ccb::sim::messages::push( world(),  m_bad, _( "A blinding flash strikes you!" ) );
            if( ccb::sim::WorldRuntime *const wr = world() ) {
                explosion_handler::flashbang( *wr, p );
            }
        } else {
            ccb::sim::messages::push( world(),  _( "Small flashes surround you." ) );
        }
    }
}

bool Character::on_map_regen_trap( map &here, const tripoint_bub_ms &p )
{
    add_msg_if_player( m_warning, _( "Your surroundings shift!" ) );
    tripoint_abs_omt omt_pos = pos_abs_omt();
    const update_mapgen_id &regen_mapgen = here.tr_at( p ).map_regen_target();
    here.remove_trap( p );
    const ret_val<void> has_colliding_vehicle = run_mapgen_update_func( here.world(), regen_mapgen,
            omt_pos, {}, nullptr, false );
    if( !has_colliding_vehicle.success() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "trapfunc::map_regen_collision",
            string_format(
                _( "Failed to generate the new map, probably due to collision with %s vehicle/appliance." ),
                has_colliding_vehicle.str() ) );
        return false;
    }
    if( here.world() != nullptr ) {
        set_queued_points( *here.world() );
    }
    here.set_seen_cache_dirty( p );
    here.set_transparency_cache_dirty( p.z() );
    return true;
}

void Creature::apply_life_drain_trap()
{
    deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_pure, 1 ) );
}

void Character::apply_life_drain_trap()
{
    hurtall( 1, nullptr );
}
