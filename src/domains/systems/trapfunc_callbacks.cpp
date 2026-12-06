#include "domains/map/trap.h" // IWYU pragma: associated

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/systems/trapfunc_split_internal.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/game/viewer.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"


static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_pure( "pure" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_slimed( "slimed" );
static const efftype_id effect_tetanus( "tetanus" );
static const json_character_flag json_flag_INFECTION_IMMUNE( "INFECTION_IMMUNE" );
static const mtype_id mon_blob( "mon_blob" );
static const species_id species_ROBOT( "ROBOT" );
static const trait_id trait_INFRESIST( "INFRESIST" );
static const trap_str_id tr_shotgun_2( "tr_shotgun_2" );

void Character::on_thin_ice_collapse( const ter_t &cur )
{
    if( cur.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
        ccb::domains::character::set_underwater( *this, true );
        if( ccb::sim::WorldRuntime *const wr = world(); wr != nullptr ) {
            ccb::domains::game::water_affect_items( *wr, *this );
        }
        add_msg_if_player( m_bad, _( "You are underwater and struggling to stay afloat!" ) );
    } else if( cur.has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ) {
        if( ccb::sim::WorldRuntime *const wr = world(); wr != nullptr ) {
            ccb::domains::game::water_affect_items( *wr, *this );
        }
        add_msg_if_player( m_bad, _( "You're wet and cold from the water." ) );
    }
}

bool monster::on_cot_stumble()
{
    // Haha, only monsters stumble over a cot, humans are smart.
    ccb::sim::messages::push( world(),  m_good, _( "The %s stumbles over the cot!" ), get_name() );
    mod_moves( -get_speed() );
    return true;
}

void Creature::on_mounted_trap_step( const tripoint_bub_ms & )
{
    debugmsg( "non-monster creature passed to mount_step_on_trap_make_slow_give_msg" );
}

void monster::on_mounted_trap_step( const tripoint_bub_ms &p )
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return;
    }
    map &here = wr->current_map();
    Character *rider = nullptr;
    if( wr->creatures() != nullptr ) {
        for( npc &guy : wr->creatures()->all_npcs() ) {
            if( guy.pos_bub() == p && guy.pos_bub() == pos_bub() ) {
                rider = &guy;
                break;
            }
        }
    }
    if( !rider ) {
        rider = wr->primary_character() != nullptr ? &wr->player() : nullptr;
    }
    if( rider != nullptr ) {
        rider->add_msg_player_or_npc( m_warning, _( "Your %s stepped on a %s!" ),
                                      _( "<npcname>'s %s stepped on a %s!" ),
                                      get_name(), here.tr_at( p ).name() );
        rider->mod_moves( -get_speed() * 0.8 );
    }
}

void Character::try_apply_tetanus_cut( const int total_cut_dmg, const int resist_chance,
                                       const int normal_chance )
{
    if( !has_flag( json_flag_INFECTION_IMMUNE ) && total_cut_dmg > 0 ) {
        const int chance_in = has_trait( trait_INFRESIST ) ? resist_chance : normal_chance;
        if( ccb::sim::random::chance( world(),  chance_in ) ) {
            add_effect( effect_tetanus, 1_turns, true );
        }
    }
}

void monster::on_tripwire_trap( map &here, const tripoint_bub_ms &p )
{
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
    if( has_effect( effect_ridden ) && wr != nullptr && wr->primary_character() != nullptr ) {
        Character &player_character = wr->player();
        ccb::sim::messages::push( player_character.world(),  m_bad, _( "Your %s trips over a tripwire!" ),
                                  get_name() );
        std::vector<tripoint_bub_ms> valid;
        for( const tripoint_bub_ms &jk : here.points_in_radius( p, 1 ) ) {
            if( ccb::domains::game::is_empty( *wr, jk ) ) {
                valid.push_back( jk );
            }
        }
        if( !valid.empty() ) {
            player_character.setpos( here, random_entry( player_character.world(),  valid ) );
            setpos( player_character.pos_abs() );
        }
        player_character.mod_moves( -get_speed() * 1.5 );
        ccb::domains::game::update_map( *wr, player_character );
    } else {
        stumble_involuntary();
    }
    if( ccb::sim::random::range( here.world(),  0, 10 ) > get_dodge() ) {
        deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_pure,
                     ccb::sim::random::range( here.world(),  1, 4 ) ) );
    }
}

void Character::on_tripwire_trap( map &here, const tripoint_bub_ms &p )
{
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
    std::vector<tripoint_bub_ms> valid;
    if( wr != nullptr ) {
        for( const tripoint_bub_ms &jk : here.points_in_radius( p, 1 ) ) {
            if( ccb::domains::game::is_empty( *wr, jk ) ) {
                valid.push_back( jk );
            }
        }
    }
    if( !valid.empty() ) {
        setpos( here, random_entry( here.world(),  valid ) );
    }
    mod_moves( -get_speed() * 1.5 );
    if( wr != nullptr && this == &wr->u() ) {
        ccb::domains::game::update_map( *wr, *this );
    }
    if( !is_mounted() ) {
        ///\EFFECT_DEX decreases chance of taking damage from a tripwire trap
        if( ccb::sim::random::range( here.world(),  5, 20 ) > get_dex() ) {
            hurtall( ccb::sim::random::range( here.world(),  1, 4 ), nullptr );
        }
    }
}

void Character::on_crossbow_trap_hit( map &, bool &add_bolt )
{
    ///\EFFECT_DODGE reduces chance of being hit by crossbow trap
    if( !ccb::sim::random::chance( world(),  4 ) &&
        ccb::sim::random::range( world(),  8, 20 ) > get_dodge() ) {
        bodypart_id hit = bodypart_str_id::NULL_ID();
        switch( ccb::sim::random::range( world(),  1, 10 ) ) {
            case  1:
                hit = ccb::sim::random::chance( world(),  2 ) ? bodypart_id( "foot_l" ) : bodypart_id( "foot_r" );
                break;
            case  2:
            case  3:
            case  4:
                hit = ccb::sim::random::chance( world(),  2 ) ? bodypart_id( "leg_l" ) : bodypart_id( "leg_r" );
                break;
            case  5:
            case  6:
            case  7:
            case  8:
            case  9:
                hit = bodypart_id( "torso" );
                break;
            case 10:
                hit = bodypart_id( "head" );
                break;
        }
        //~ %s is bodypart
        add_msg_if_player( m_bad, _( "Your %s is hit!" ), body_part_name( hit ) );
        deal_damage( nullptr, hit, damage_instance( damage_cut, ccb::sim::random::range( world(),  20,
                     30 ) ) );
        add_bolt = !ccb::sim::random::chance( world(),  10 );
    } else {
        add_msg_player_or_npc( m_neutral, _( "You dodge the shot!" ),
                               _( "<npcname> dodges the shot!" ) );
    }
}

void Creature::on_crossbow_trap_hit( map &here, bool &add_bolt )
{
    const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
    const bool seen = ( wr != nullptr && wr->player_view() != nullptr ) ?
                      wr->player_view()->sees( here, *this ) : false;
    int chance = 0;
    // adapted from shotgun code - chance of getting hit depends on size
    switch( get_size() ) {
        case creature_size::tiny:
            chance = 50;
            break;
        case creature_size::small:
            chance = 8;
            break;
        case creature_size::medium:
            chance = 6;
            break;
        case creature_size::large:
            chance = 4;
            break;
        case creature_size::huge:
            chance = 1;
            break;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Invalid Creature size class." );
            break;
    }
    if( ccb::sim::random::chance( here.world(),  chance ) ) {
        if( seen ) {
            ccb::sim::messages::push( here.world(),  m_bad, _( "A bolt shoots out and hits the %s!" ),
                                      get_name() );
        }
        deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_cut,
                     ccb::sim::random::range( here.world(),  20, 30 ) ) );
        add_bolt = !ccb::sim::random::chance( here.world(),  10 );
    } else if( seen ) {
        ccb::sim::messages::push( here.world(),  m_neutral, _( "A bolt shoots out, but misses the %s." ),
                                  get_name() );
    }
}

void Character::on_shotgun_trap_hit( map &here, const tripoint_bub_ms &p, int &shots )
{
    ///\EFFECT_STR_MAX increases chance of two shots from shotgun trap
    shots = ( ccb::sim::random::chance( here.world(),  8 ) ||
              ccb::sim::random::chance( here.world(),  20 - get_str_base() ) ? 2 : 1 );
    if( here.tr_at( p ) != tr_shotgun_2 ) {
        shots = 1;
    }
    ///\EFFECT_DODGE reduces chance of being hit by shotgun trap
    if( ccb::sim::random::range( here.world(),  5, 50 ) > get_dodge() ) {
        bodypart_id hit = bodypart_str_id::NULL_ID();
        switch( ccb::sim::random::range( here.world(),  1, 10 ) ) {
            case  1:
                hit = ccb::sim::random::chance( here.world(),
                                                2 ) ? bodypart_id( "foot_l" ) : bodypart_id( "foot_r" );
                break;
            case  2:
            case  3:
            case  4:
                hit = ccb::sim::random::chance( here.world(),
                                                2 ) ? bodypart_id( "leg_l" ) : bodypart_id( "leg_r" );
                break;
            case  5:
            case  6:
            case  7:
            case  8:
            case  9:
                hit = bodypart_id( "torso" );
                break;
            case 10:
                hit = bodypart_id( "head" );
                break;
        }
        //~ %s is bodypart
        add_msg_if_player( m_bad, _( "Your %s is hit!" ), body_part_name( hit ) );
        deal_damage( nullptr, hit, damage_instance( damage_bullet, ccb::sim::random::range( here.world(),
                     40 * shots, 60 * shots ) ) );
    } else {
        add_msg_player_or_npc( m_neutral, _( "You dodge the shot!" ),
                               _( "<npcname> dodges the shot!" ) );
    }
}

void Creature::on_shotgun_trap_hit( map &here, const tripoint_bub_ms &p, int &shots )
{
    const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
    const bool seen = ( wr != nullptr && wr->player_view() != nullptr ) ?
                      wr->player_view()->sees( here, *this ) : false;
    int chance = 0;
    switch( get_size() ) {
        case creature_size::tiny:
            chance = 100;
            break;
        case creature_size::small:
            chance = 16;
            break;
        case creature_size::medium:
            chance = 12;
            break;
        case creature_size::large:
            chance = 8;
            break;
        case creature_size::huge:
            chance = 2;
            break;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Invalid Creature size class." );
            break;
    }
    shots = ( ccb::sim::random::chance( here.world(),  8 ) ||
              ccb::sim::random::chance( here.world(),  chance ) ? 2 : 1 );
    if( here.tr_at( p ) != tr_shotgun_2 ) {
        shots = 1;
    }
    if( seen ) {
        ccb::sim::messages::push( here.world(),  m_bad, _( "A shotgun fires and hits the %s!" ),
                                  get_name() );
    }
    deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bullet,
                 ccb::sim::random::range( here.world(),  40 * shots, 60 * shots ) ) );
}

int monster::heavy_snare_bash_damage() const
{
    switch( get_size() ) {
        case creature_size::tiny:
        case creature_size::small:
            return 20;
        case creature_size::medium:
            return 10;
        default:
            return 0;
    }
}

void Creature::on_goo_trap_effect( map &here )
{
    for( const bodypart_id &bp : get_ground_contact_bodyparts() ) {
        add_env_effect( effect_slimed, bp, 6, 2_minutes );
    }
    if( ccb::sim::random::chance( here.world(),  3 ) ) {
        for( const bodypart_id &bp : get_ground_contact_bodyparts() ) {
            deal_damage( nullptr, bp, damage_instance( damage_cut, 5 ) );
        }
        std::vector<bodypart_id> bps = get_ground_contact_bodyparts();
        add_msg_player_or_npc( m_bad,
                               string_format( _( "The acidic goo eats away at your %s!" ),
                                       string_for_ground_contact_bodyparts( bps ) ),
                               string_format( _( "The acidic goo eats away at <npcname>'s %s!" ),
                                       string_for_ground_contact_bodyparts( bps ) ) );
        check_dead_state( &here );
    }
}

void monster::on_goo_trap_effect( map &here )
{
    if( has_effect( effect_ridden ) ) {
        ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            ccb::domains::character::forced_dismount( wr->player() );
        }
    }
    //All monsters except for blobs get a speed decrease
    if( type->id != mon_blob ) {
        set_speed_base( get_speed_base() - 15 );
        //All monsters that aren't blobs or robots transform into a blob
        if( !type->in_species( species_ROBOT ) ) {
            poly( mon_blob );
            set_hp( get_speed() );
        }
    } else {
        set_speed_base( get_speed_base() + 15 );
        set_hp( get_speed() );
    }
}

bool monster::on_dissector_trap_precheck( map &here, const tripoint_bub_ms &p,
        const bool player_sees )
{
    if( type->in_species( species_ROBOT ) ) {
        //The monster is a robot. So the dissector should not try to dissect the monsters flesh.
        //Dissector error sound.
        sounds::sound( here.world(), p, 4, sounds::sound_t::electronic_speech,
                       _( "BEEPBOOP!  Please remove non-organic object." ), false, "speech", "robot" );
        add_msg_player_or_npc( m_bad, _( "The dissector lights up, and shuts down." ),
                               _( "The dissector lights up, and shuts down." ) );
        return false;
    }
    // distribute damage amongst player and horse
    if( has_effect( effect_ridden ) && mounted_player ) {
        Character *ch = mounted_player;
        ch->deal_damage( nullptr, bodypart_id( "head" ), damage_instance( damage_cut, 15 ) );
        ch->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_cut, 20 ) );
        ch->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_cut, 12 ) );
        ch->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_cut, 12 ) );
        ch->deal_damage( nullptr, bodypart_id( "hand_r" ), damage_instance( damage_cut, 10 ) );
        ch->deal_damage( nullptr, bodypart_id( "hand_l" ), damage_instance( damage_cut, 10 ) );
        ch->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_cut, 12 ) );
        ch->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_cut, 12 ) );
        ch->deal_damage( nullptr, bodypart_id( "foot_l" ), damage_instance( damage_cut, 10 ) );
        ch->deal_damage( nullptr, bodypart_id( "foot_r" ), damage_instance( damage_cut, 10 ) );
        if( player_sees ) {
            ch->add_msg_player_or_npc( m_bad, _( "Electrical beams emit from the floor and slice your flesh!" ),
                                       _( "Electrical beams emit from the floor and slice <npcname>s flesh!" ) );
        }
        ch->check_dead_state( &here );
    }
    return true;
}

