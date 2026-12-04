#include "trap.h" // IWYU pragma: associated

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "explosion.h"
#include "game.h"
#include "item.h"
#include "map.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "mapgen_functions.h"
#include "mapgendata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "player_control.h"
#include "point.h"
#include "ranged.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "timed_event.h"
#include "translations.h"
#include "units.h"
#include "viewer.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"

static const bionic_id bio_shock_absorber( "bio_shock_absorber" );

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_pure( "pure" );

static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_immobilization( "immobilization" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_slimed( "slimed" );
static const efftype_id effect_tetanus( "tetanus" );

static const flag_id json_flag_PROXIMITY( "PROXIMITY" );
static const flag_id json_flag_UNCONSUMED( "UNCONSUMED" );

static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_bolt_steel( "bolt_steel" );
static const itype_id itype_bullwhip( "bullwhip" );
static const itype_id itype_crossbow( "crossbow" );
static const itype_id itype_glass_shard( "glass_shard" );
static const itype_id itype_grapnel( "grapnel" );
static const itype_id itype_grenade_act( "grenade_act" );
static const itype_id itype_light_snare_kit( "light_snare_kit" );
static const itype_id itype_pointy_stick( "pointy_stick" );
static const itype_id itype_rope_30( "rope_30" );
static const itype_id itype_shotgun_d( "shotgun_d" );
static const itype_id itype_shotgun_s( "shotgun_s" );
static const itype_id itype_string_36( "string_36" );

static const json_character_flag json_flag_INFECTION_IMMUNE( "INFECTION_IMMUNE" );

static const material_id material_kevlar( "kevlar" );
static const material_id material_steel( "steel" );
static const material_id material_stone( "stone" );
static const material_id material_veggy( "veggy" );

static const mtype_id mon_blob( "mon_blob" );
static const mtype_id mon_shadow( "mon_shadow" );
static const mtype_id mon_shadow_snake( "mon_shadow_snake" );

static const skill_id skill_throw( "throw" );

static const species_id species_ROBOT( "ROBOT" );

static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_floor_green( "t_floor_green" );
static const ter_str_id ter_t_floor_red( "t_floor_red" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_rock_blue( "t_rock_blue" );
static const ter_str_id ter_t_rock_green( "t_rock_green" );
static const ter_str_id ter_t_rock_red( "t_rock_red" );

static const trait_id trait_INFRESIST( "INFRESIST" );

static const trap_str_id tr_pit( "tr_pit" );
static const trap_str_id tr_shotgun_1( "tr_shotgun_1" );
static const trap_str_id tr_shotgun_2( "tr_shotgun_2" );
static const trap_str_id tr_temple_flood( "tr_temple_flood" );

// A pit becomes less effective as it fills with corpses.
static float pit_effectiveness( map &here, const tripoint_bub_ms &p )
{
    units::volume corpse_volume = 0_ml;
    for( item &pit_content : here.i_at( p ) ) {
        if( pit_content.is_corpse() ) {
            corpse_volume += pit_content.volume();
        }
    }

    // 10 zombies; see item::volume
    const units::volume filled_volume = 10 * units::from_milliliter<float>( 62500 );

    return std::max( 0.0f, 1.0f - corpse_volume / filled_volume );
}

static void mount_step_on_trap_make_slow_give_msg( Creature *z, const tripoint_bub_ms &p )
{
    if( !z ) { // should never happen
        debugmsg( "non-monster creature passed to mount_step_on_trap_make_slow_give_msg" );
        return;
    }
    z->on_mounted_trap_step( p );
}

static void try_apply_tetanus( Creature *c, int total_cut_dmg, int resist_chance = 256,
                               int normal_chance = 35 )
{
    if( c != nullptr ) {
        c->try_apply_tetanus_cut( total_cut_dmg, resist_chance, normal_chance );
    }
}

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

namespace
{
namespace impl
{

bool none( map &, const tripoint_bub_ms &, Creature *, item * )
{
    return false;
}

bool bubble( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    // tiny animals don't trigger bubble wrap
    if( c != nullptr && c->get_size() == creature_size::tiny ) {
        return false;
    }
    if( c != nullptr ) {
        c->add_msg_player_or_npc( m_warning, _( "You step on some bubble wrap!" ),
                                  _( "<npcname> steps on some bubble wrap!" ) );
        if( c->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( ( c->world() != nullptr ? c->world() : here.world() ),  m_warning,
                                      _( "Your %s steps on some bubble wrap!" ), c->get_name() );
        }
    }
    sounds::sound( here.world(), p, 18, sounds::sound_t::alarm, _( "Pop!" ), false, "trap",
                   "bubble_wrap" );
    here.remove_trap( p );
    return true;
}

bool thin_ice( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals aren't affected specially
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }

    if( c->has_flag( mon_flag_AQUATIC ) || c->has_flag( mon_flag_FLIES ) ) {
        return false;
    }

    // If this tile has an original terrain recorded (from a phase change),
    // restore that instead of blindly switching to water based on ice flags.
    if( ccb::domains::maps::has_original_terrain_at( here,  p ) ) {
        const ter_id orig = ccb::domains::maps::get_original_terrain_at( here,  p );
        here.ter_set( p, orig );
        here.remove_trap( p );
    } else if( here.ter( p ).obj().bash->ter_set ) {
        here.ter_set( p, here.ter( p ).obj().bash->ter_set );
        here.remove_trap( p );
    } else {
        return false;
    }
    // Apply appropriate effects depending on what the restored terrain is.
    c->on_thin_ice_collapse( here.ter( p ).obj() );

    return true;
}

bool thick_ice( map &here, const tripoint_bub_ms &, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals aren't affected specially
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }

    if( c->has_flag( mon_flag_AQUATIC ) || c->has_flag( mon_flag_FLIES ) ) {
        return false;
    }

    // Basic chance: 1 in 4 to fall (downed), otherwise stumble.
    if( ccb::sim::random::chance( ( c->world() != nullptr ? c->world() : here.world() ),  4 ) ) {
        c->add_msg_player_or_npc( m_bad, _( "You slip on the thick ice and fall down!" ),
                                  _( "<npcname> slips on the thick ice and falls down!" ) );
        c->add_effect( effect_downed, 1_turns );
        // Losing extra moves when falling
        c->mod_moves( -static_cast<int>( c->get_speed() * 2 ) );
    } else {
        c->add_msg_player_or_npc( m_warning, _( "You stumble on the thick ice." ),
                                  _( "<npcname> stumbles on the thick ice." ) );
        c->mod_moves( -static_cast<int>( c->get_speed() / 2 ) );
    }

    return true;
}

bool glass( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // Only a chance to step on the glass, dependent on size
    if( !ccb::sim::random::ratio( here.world(),  occupied_tile_fraction( c->get_size() ), 1.0f ) ) {
        return false;
    }
    c->add_msg_player_or_npc( m_warning, _( "You step on some glass!" ),
                              _( "<npcname> steps on some glass!" ) );

    const int dmg = std::max( 0, ccb::sim::random::range( here.world(),  -10, 5 ) );
    if( dmg > 0 ) {
        c->mod_moves( -c->get_speed() * 0.8 );
        c->deal_damage( nullptr, random_entry( here.world(),  c->get_ground_contact_bodyparts() ),
                        damage_instance( damage_cut, dmg ) );
    }
    sounds::sound( here.world(), p, 8, sounds::sound_t::combat, _( "glass cracking!" ), false, "trap",
                   "glass" );
    here.remove_trap( p );
    c->check_dead_state( &here );
    return true;
}

bool cot( map &, const tripoint_bub_ms &, Creature *c, item * )
{
    return c != nullptr && c->on_cot_stumble();
}

bool beartrap( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    // tiny animals don't trigger bear traps
    if( c != nullptr && c->get_size() == creature_size::tiny ) {
        return false;
    }
    sounds::sound( here.world(), p, 8, sounds::sound_t::combat, _( "SNAP!" ), false, "trap",
                   "bear_trap" );
    here.remove_trap( p );
    if( c != nullptr ) {
        // What got hit?
        const bodypart_id hit = random_entry( here.world(),  c->get_ground_contact_bodyparts( true ) );

        // Messages
        c->add_msg_player_or_npc( m_bad,
                                  string_format( _( "A bear trap closes on your %s!" ), body_part_name_accusative( hit ) ),
                                  string_format( _( "A bear trap closes on <npcname>'s %s!" ), body_part_name( hit ) ) );

        if( c->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( here.world(),  m_warning, _( "Your %s is caught by a beartrap!" ),
                                      c->get_name() );
        }
        // Actual effects
        c->add_effect( effect_beartrap, 1_turns, hit, true );
        damage_instance d;
        d.add_damage( damage_bash, 12 );
        d.add_damage( damage_cut, 18 );
        dealt_damage_instance dealt_dmg = c->deal_damage( nullptr, hit, d );

        try_apply_tetanus( c, dealt_dmg.type_damage( damage_cut ), 512, 128 );
        c->check_dead_state( &here );
    } else {
        here.spawn_item( p, itype_beartrap );
    }

    return true;
}

bool board( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    const std::string trap_name = here.tr_at( p ).name();
    // Only a chance to step on the board, dependent on size
    if( !ccb::sim::random::ratio( here.world(),  occupied_tile_fraction( c->get_size() ), 1.0f ) ) {
        return false;
    }
    c->add_msg_if_player( m_bad, _( "You step on a %s!" ), trap_name );
    c->add_msg_if_npc( _( "%s steps on a %s!" ), c->disp_name( false, true ), trap_name );
    if( c->has_effect( effect_ridden ) ) {
        mount_step_on_trap_make_slow_give_msg( c, p );
    } else {
        c->mod_moves( -c->get_speed() * 0.8 );
    }
    dealt_damage_instance dd = c->deal_damage( nullptr,
                               random_entry( here.world(),  c->get_ground_contact_bodyparts() ),
                               damage_instance( damage_cut, ccb::sim::random::range( here.world(),  3, 5 ) ) );
    try_apply_tetanus( c, dd.type_damage( damage_cut ) );
    c->check_dead_state( &here );
    // Weight of 100kg+ is guaranteed to break the trap, linear chance as weight increases
    if( ccb::sim::random::ratio( here.world(),  c->get_weight() / 1_kilogram, 100 ) ) {
        // destroy trap
        here.remove_trap( p );
        c->add_msg_player_or_npc( _( "You destroy the %s as you step on it!" ),
                                  _( "<npcname> destroys a %s as they move over it!" ), trap_name );
    } else if( ccb::sim::random::ratio( here.world(),  40, 100 ) ) {
        // 40% chance disarm trap
        here.tr_at( p ).on_disarmed( here, p );
    }
    return true;
}

bool caltrops( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    const std::string trap_name = here.tr_at( p ).name();
    // Only a chance to step on the caltrop, dependent on size
    if( !ccb::sim::random::ratio( here.world(),  occupied_tile_fraction( c->get_size() ), 1.0f ) ) {
        return false;
    }
    c->add_msg_if_player( m_bad, _( "You step on a sharp %s!" ), trap_name );
    c->add_msg_if_npc( _( "%s steps on a sharp %s!" ), c->disp_name( false, true ), trap_name );
    if( c->has_effect( effect_ridden ) ) {
        mount_step_on_trap_make_slow_give_msg( c, p );
    } else {
        c->mod_moves( -c->get_speed() * 0.8 );
    }
    dealt_damage_instance dd = c->deal_damage( nullptr,
                               random_entry( here.world(),  c->get_ground_contact_bodyparts() ),
                               damage_instance( damage_cut, ccb::sim::random::range( here.world(),  9, 15 ) ) );
    try_apply_tetanus( c, dd.type_damage( damage_cut ) );
    // Weight of 200kg+ is guaranteed to break the trap, linear chance as weight increases
    // Arbitrary value, picked from hulk's weight value.
    if( ccb::sim::random::ratio( here.world(),  c->get_weight() / 1_kilogram, 200 ) ) {
        // destroy trap
        here.remove_trap( p );
        c->add_msg_player_or_npc( _( "You destroy the %s as you step on it!" ),
                                  _( "<npcname> destroys a %s as they move over it!" ), trap_name );
    } else if( ccb::sim::random::ratio( here.world(),  20, 100 ) ) {
        // 20% chance disarm trap
        here.tr_at( p ).on_disarmed( here, p );
    }
    c->check_dead_state( &here );
    return true;
}

bool caltrops_glass( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // Only a chance to step on the caltrop, dependent on size
    if( !ccb::sim::random::ratio( here.world(),  occupied_tile_fraction( c->get_size() ), 1.0f ) ) {
        return false;
    }
    c->add_msg_if_player( m_bad, _( "You step on a sharp %s!" ), here.tr_at( p ).name() );
    c->add_msg_if_npc( _( "%s steps on a sharp %s!" ), c->disp_name( false, true ),
                       here.tr_at( p ).name() );
    if( c->has_effect( effect_ridden ) ) {
        mount_step_on_trap_make_slow_give_msg( c, p );
    } else {
        c->mod_moves( -c->get_speed() * 0.8 );
    }
    c->deal_damage( nullptr, random_entry( here.world(),  c->get_ground_contact_bodyparts() ),
                    damage_instance( damage_cut, ccb::sim::random::range( here.world(),  3, 10 ) ) );
    c->check_dead_state( &here );
    add_msg_if_player_sees( here.world(), p, _( "The shards shatter!" ) );
    sounds::sound( here.world(), p, 8, sounds::sound_t::combat, _( "glass cracking!" ), false, "trap",
                   "glass_caltrops" );
    here.remove_trap( p );
    return true;
}

bool eocs( map &here, const tripoint_bub_ms &p, Creature *critter, item * )
{
    if( !critter ) {
        return false;
    }
    here.remove_trap( p );
    return true;
}

bool tripwire( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals don't trigger tripwires, they just squeeze under it
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }
    c->add_msg_player_or_npc( m_bad, _( "You trip over a tripwire!" ),
                              _( "<npcname> trips over a tripwire!" ) );
    c->on_tripwire_trap( here, p );
    c->check_dead_state( &here );
    return true;
}

bool crossbow( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    bool add_bolt = true;
    if( c != nullptr ) {
        if( c->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( here.world(),  m_neutral, _( "Your %s triggers a crossbow trap." ),
                                      c->get_name() );
        }
        c->add_msg_player_or_npc( m_neutral, _( "You trigger a crossbow trap!" ),
                                  _( "<npcname> triggers a crossbow trap!" ) );
        c->on_crossbow_trap_hit( here, add_bolt );
        c->check_dead_state( &here );
    }
    here.remove_trap( p );
    here.spawn_item( p, itype_crossbow );
    here.spawn_item( p, itype_string_36 );
    if( add_bolt ) {
        here.spawn_item( p, itype_bolt_steel, 1, 1 );
    }
    return true;
}

bool shotgun( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    sounds::sound( here.world(), p, MAX_VIEW_DISTANCE, sounds::sound_t::combat, _( "Kerblam!" ), false,
                   "fire_gun", here.tr_at( p ) == tr_shotgun_1 ? "shotgun_s" : "shotgun_d" );
    int shots = 1;
    if( c != nullptr ) {
        if( c->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( here.world(),  m_neutral, _( "Your %s triggers a shotgun trap!" ),
                                      c->get_name() );
        }
        c->add_msg_player_or_npc( m_neutral, _( "You trigger a shotgun trap!" ),
                                  _( "<npcname> triggers a shotgun trap!" ) );
        c->on_shotgun_trap_hit( here, p, shots );
        c->check_dead_state( &here );
    }

    here.spawn_item( p, here.tr_at( p ) == tr_shotgun_1 ? itype_shotgun_s : itype_shotgun_d );
    here.spawn_item( p, itype_string_36 );
    here.remove_trap( p );
    return true;
}

bool blade( map &here, const tripoint_bub_ms &, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    if( c->has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( here.world(),  m_bad, _( "A blade swings out and hacks your %s!" ),
                                  c->get_name() );
    }
    c->add_msg_player_or_npc( m_bad, _( "A blade swings out and hacks your torso!" ),
                              _( "A blade swings out and hacks <npcname>'s torso!" ) );
    damage_instance d;
    d.add_damage( damage_bash, 12 );
    d.add_damage( damage_cut, 30 );
    c->deal_damage( nullptr, bodypart_id( "torso" ), d );
    c->check_dead_state( &here );
    return true;
}

bool snare_light( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    sounds::sound( here.world(), p, 4, sounds::sound_t::combat, _( "Snap!" ), false, "trap",
                   "snare" );
    // Trap is always destroyed when triggered (function is not called unless trap is triggered, even if creature steps on tile)
    here.remove_trap( p );
    if( c == nullptr ) {
        return false;
    }

    if( c->get_size() == creature_size::tiny || c->get_size() == creature_size::small ) {
        // The lightsnare effect multiplies speed by 0.01 so on average this is actually 10,000 turns duration.
        // Creatures can still escape earlier (possibly much earlier) based on their melee dice(for creatures) or strength/limb scores (character)
        c->add_effect( effect_lightsnare, 100_turns, true );
        if( c->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( here.world(),  m_bad, _( "A snare closes on your %s's leg!" ),
                                      c->get_name() );
        }
        c->add_msg_player_or_npc( m_bad, _( "A snare closes on your leg." ),
                                  _( "A snare closes on <npcname>s leg." ) );
    }

    // Always get trap components back on triggering tile
    here.spawn_item( p, itype_light_snare_kit );
    return true;
}

bool snare_heavy( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    sounds::sound( here.world(), p, 4, sounds::sound_t::combat, _( "Snap!" ), false, "trap",
                   "snare" );
    here.remove_trap( p );
    if( c == nullptr ) {
        return false;
    }
    // Determine what got hit
    const bodypart_id hit = ccb::sim::random::chance( here.world(),
                            2 ) ? bodypart_id( "leg_l" ) : bodypart_id( "leg_r" );
    if( c->has_effect( effect_ridden ) ) {
        ccb::sim::messages::push( here.world(),  m_bad, _( "A snare closes on your %s's leg!" ),
                                  c->get_name() );
    }
    //~ %s is bodypart name in accusative.
    c->add_msg_player_or_npc( m_bad, _( "A snare closes on your %s." ),
                              _( "A snare closes on <npcname>s %s." ), body_part_name_accusative( hit ) );

    // Actual effects
    c->add_effect( effect_heavysnare, 1_turns, hit, true );
    c->deal_damage( nullptr, hit, damage_instance( damage_bash, c->heavy_snare_bash_damage() ) );
    c->check_dead_state( &here );
    return true;
}

bool snare_species( map &here, const tripoint_bub_ms &p, Creature *critter, item * )
{
    if( !critter ) { // Nothing to capture
        return false;
    }
    const trap &laid_trap = here.tr_at( p );

    if( laid_trap.is_null() ) {
        return false; //Should never happen but just in case
    }

    if( !laid_trap.trap_item_type.has_value() ) {
        debugmsg( "Active trap %s has no stored item to determine species value.  Removing trap to avoid crashing.",
                  laid_trap.name() );
        here.remove_trap( p );
        return false;
    }

    item trap_item = item( item::find_type( laid_trap.trap_item_type.value() ) );

    if( !ccb::domains::items::has_property( trap_item,  "capture_species" ) ) {
        debugmsg( "placed trap's item type %s has no \"capture_species\" property!" );
        here.remove_trap( p );
        return false;
    }

    const std::string spec = ccb::domains::items::get_property_string( trap_item,  "capture_species" );
    const species_id species_to_capture = species_id( spec );

    if( !critter->in_species( species_to_capture ) ) {
        critter->add_msg_if_player( m_good, _( "You harmlessly pass a %1$s." ),
                                    laid_trap.name() );
        return false;
    }

    sounds::sound( here.world(), p, 8, sounds::sound_t::combat, _( "phwoom!" ), false, "trap",
                   "species_snare" );

    if( critter ) {
        const bodypart_id hit = critter->get_random_body_part_of_type( bp_type::leg );

        critter->add_msg_if_player( m_bad, _( "A %1$s catches your %2$s!" ),
                                    laid_trap.name(), hit->name.translated() );

        if( critter->has_effect( effect_ridden ) ) {
            ccb::sim::messages::push( here.world(),  m_warning, _( "Your %1$s is caught by a %2$s!" ),
                                      critter->get_name(), laid_trap.name() );
        }
        if( here.world() == nullptr || critter != &here.world()->u() ) {
            add_msg_if_player_sees( here.world(), p, _( "%1$s is caught by a %2$s!" ),
                                    critter->get_name(), laid_trap.name() );
        }
        // Actual effects
        critter->add_effect( effect_immobilization, 10_turns, hit );
        critter->check_dead_state( &here );
    }

    here.remove_trap( p );
    return true;
}

bool landmine( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    // tiny animals are too light to trigger land mines
    if( c != nullptr && c->get_size() == creature_size::tiny ) {
        return false;
    }
    if( c != nullptr ) {
        c->add_msg_player_or_npc( m_bad, _( "You trigger a land mine!" ),
                                  _( "<npcname> triggers a land mine!" ) );
    }
    explosion_handler::explosion( c, &here, p, 18, 0.5, false, 8 );
    here.remove_trap( p );
    return true;
}

bool boobytrap( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c != nullptr ) {
        c->add_msg_player_or_npc( m_bad, _( "You trigger a booby trap!" ),
                                  _( "<npcname> triggers a booby trap!" ) );
    }

    item grenade( itype_grenade_act );
    grenade.active = true;
    here.add_item( p, grenade );

    here.remove_trap( p );
    return true;
}

bool goo( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    here.remove_trap( p );
    if( c == nullptr ) {
        return false;
    }
    c->add_msg_player_or_npc( m_bad, _( "You step in a puddle of thick goo." ),
                              _( "<npcname> steps in a puddle of thick goo." ) );
    c->on_goo_trap_effect( here );
    return true;
}

bool dissector( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    const bool player_sees = ( here.world() != nullptr && here.world()->player_view() != nullptr ) ?
                             here.world()->player_view()->sees( here, p ) : false;
    if( !c->on_dissector_trap_precheck( here, p, player_sees ) ) {
        return false;
    }

    //~ the sound of a dissector dissecting
    sounds::sound( here.world(), p, 10, sounds::sound_t::combat, _( "BRZZZAP!" ), false, "trap",
                   "dissector" );
    if( player_sees ) {
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "Electrical beams emit from the floor and slice the %s!" ), c->get_name() );
    }
    c->deal_damage( nullptr, bodypart_id( "head" ), damage_instance( damage_cut, 15 ) );
    c->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_cut, 20 ) );
    c->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_cut, 12 ) );
    c->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_cut, 12 ) );
    c->deal_damage( nullptr, bodypart_id( "hand_r" ), damage_instance( damage_cut, 10 ) );
    c->deal_damage( nullptr, bodypart_id( "hand_l" ), damage_instance( damage_cut, 10 ) );
    c->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_cut, 12 ) );
    c->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_cut, 12 ) );
    c->deal_damage( nullptr, bodypart_id( "foot_l" ), damage_instance( damage_cut, 10 ) );
    c->deal_damage( nullptr, bodypart_id( "foot_r" ), damage_instance( damage_cut, 10 ) );

    c->check_dead_state( &here );
    return true;
}

bool pit( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals aren't hurt by falling into pits
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }
    const float eff = pit_effectiveness( here, p );
    c->add_msg_player_or_npc( m_bad, _( "You fall in a pit!" ), _( "<npcname> falls in a pit!" ) );
    c->add_effect( effect_in_pit, 1_turns, true );
    c->on_pit_fall_trap( p, eff );
    c->check_dead_state( &here );
    return true;
}

bool pit_spikes( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals aren't hurt by falling into spiked pits
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }
    c->add_msg_player_or_npc( m_bad, _( "You fall in a spiked pit!" ),
                              _( "<npcname> falls in a spiked pit!" ) );
    c->add_effect( effect_in_pit, 1_turns, true );
    c->on_spiked_pit_fall_trap( p, pit_effectiveness( here, p ) );
    c->check_dead_state( &here );
    if( ccb::sim::random::chance( here.world(),  4 ) ) {
        add_msg_if_player_sees( here.world(), p, _( "The spears break!" ) );
        here.ter_set( p, ter_t_pit );
        // 4 spears to a pit
        for( int i = 0; i < 4; i++ ) {
            if( ccb::sim::random::chance( here.world(),  3 ) ) {
                here.spawn_item( p, itype_pointy_stick );
            }
        }
    }
    return true;
}

bool pit_glass( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    // tiny animals aren't hurt by falling into glass pits
    if( c->get_size() == creature_size::tiny ) {
        return false;
    }
    c->add_msg_player_or_npc( m_bad, _( "You fall in a pit filled with glass shards!" ),
                              _( "<npcname> falls in pit filled with glass shards!" ) );
    c->add_effect( effect_in_pit, 1_turns, true );
    c->on_glass_pit_fall_trap( p, pit_effectiveness( here, p ) );
    c->check_dead_state( &here );
    if( ccb::sim::random::chance( here.world(),  5 ) ) {
        add_msg_if_player_sees( here.world(), p, _( "The shards shatter!" ) );
        here.ter_set( p, ter_t_pit );
        // 20 shards in a pit.
        for( int i = 0; i < 20; i++ ) {
            if( ccb::sim::random::chance( here.world(),  3 ) ) {
                here.spawn_item( p, itype_glass_shard );
            }
        }
    }
    return true;
}

bool lava( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    c->add_msg_player_or_npc( m_bad, _( "The %s burns you horribly!" ), _( "The %s burns <npcname>!" ),
                              here.tername( p ) );
    c->on_lava_trap_burn();
    c->check_dead_state( &here );
    return true;
}

bool sinkhole( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    // tiny creatures don't trigger the sinkhole to collapse
    if( c == nullptr || c->get_size() == creature_size::tiny ) {
        return false;
    }
    const Creature::sinkhole_outcome outcome = c->on_sinkhole_trap_escape( here, p );
    if( outcome == Creature::sinkhole_outcome::ignored ) {
        return false;
    }
    if( outcome == Creature::sinkhole_outcome::escaped ) {
        here.remove_trap( p );
        here.ter_set( p, ter_t_pit );
        return true;
    }
    here.remove_trap( p );
    here.ter_set( p, ter_t_pit );
    c->mod_moves( -c->get_speed() );
    pit( here, p, c, i );
    return true;
}

bool temple_flood( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = c->world() != nullptr ? c->world() : here.world();
    // Monsters and npcs are completely ignored here, should they?
    if( rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( *c ) ) {
        c->add_msg_if_player( m_warning,
                              _( "You step on a loose tile, and water starts to flood the room!" ) );
        tripoint_bub_ms tmp = p;
        int &i = tmp.x();
        int &j = tmp.y();
        for( i = 0; i < MAPSIZE_X; i++ ) {
            for( j = 0; j < MAPSIZE_Y; j++ ) {
                if( here.tr_at( tmp ) == tr_temple_flood ) {
                    here.remove_trap( tmp );
                }
            }
        }
        if( rt->timed_events() != nullptr ) {
            rt->timed_events()->add( timed_event_type::TEMPLE_FLOOD,
                                     calendar::now( rt ) + 3_turns );
        }
        return true;
    }
    return false;
}

bool temple_toggle( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = c->world() != nullptr ? c->world() : here.world();
    // Monsters and npcs are completely ignored here, should they?
    if( rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( *c ) ) {
        c->add_msg_if_player( _( "You hear the grinding of shifting rock." ) );
        const ter_id &type = here.ter( p );
        tripoint_bub_ms tmp = p;
        int &i = tmp.x();
        int &j = tmp.y();
        for( i = 0; i < MAPSIZE_X; i++ ) {
            for( j = 0; j < MAPSIZE_Y; j++ ) {
                const ter_id &t = here.ter( tmp );
                if( type == ter_t_floor_red ) {
                    if( t == ter_t_rock_green ) {
                        here.ter_set( tmp, ter_t_floor_green );
                    } else if( t == ter_t_floor_green ) {
                        here.ter_set( tmp, ter_t_rock_green );
                    }
                } else if( type == ter_t_floor_green ) {
                    if( t == ter_t_rock_blue ) {
                        here.ter_set( tmp, ter_t_floor_blue );
                    } else if( t == ter_t_floor_blue ) {
                        here.ter_set( tmp, ter_t_rock_blue );
                    }
                } else if( type == ter_t_floor_blue ) {
                    if( t == ter_t_rock_red ) {
                        here.ter_set( tmp, ter_t_floor_red );
                    } else if( t == ter_t_floor_red ) {
                        here.ter_set( tmp, ter_t_rock_red );
                    }
                }
            }
        }

        // In case we're completely encircled by walls, replace random wall around the player with floor tile
        std::vector<tripoint_bub_ms> blocked_tiles;
        for( const tripoint_bub_ms &pnt : here.points_in_radius( p, 1 ) ) {
            if( here.impassable( pnt ) ) {
                blocked_tiles.push_back( pnt );
            }
        }

        if( blocked_tiles.size() == 8 ) {
            for( int k = 7; k >= 0 ; --k ) {
                const ter_id &t = here.ter( blocked_tiles.at( k ) );
                if( t != ter_t_rock_red &&
                    t != ter_t_rock_green &&
                    t != ter_t_rock_blue ) {
                    blocked_tiles.erase( blocked_tiles.begin() + k );
                }
            }
            const tripoint_bub_ms &pnt = random_entry( rt,  blocked_tiles );
            const ter_id &t = here.ter( pnt );
            if( t == ter_t_rock_red ) {
                here.ter_set( pnt, ter_t_floor_red );
            } else if( t == ter_t_rock_green ) {
                here.ter_set( pnt, ter_t_floor_green );
            } else if( t == ter_t_rock_blue ) {
                here.ter_set( pnt, ter_t_floor_blue );
            }
        }

        return true;
    }
    return false;
}

bool glow( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    c->on_glow_trap_effect( p );
    c->check_dead_state( &here );
    return true;
}

bool hum( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    const ccb::sim::WorldRuntime *const rt = ( c != nullptr && c->world() != nullptr ) ?
            c->world() : here.world();
    int volume = ccb::sim::random::range( rt, 1, 200 );
    std::string sfx;
    if( volume <= 10 ) {
        //~ a quiet humming sound
        sfx = _( "hrm" );
    } else if( volume <= 50 ) {
        //~ a humming sound
        sfx = _( "hrmmm" );
    } else if( volume <= 100 ) {
        //~ a loud humming sound
        sfx = _( "HRMMM" );
    } else {
        //~ a very loud humming sound
        sfx = _( "VRMMMMMM" );
    }
    sounds::sound( rt, p, volume, sounds::sound_t::activity, sfx, false, "humming", "machinery" );
    return true;
}

bool shadow( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    ccb::sim::WorldRuntime *const rt = ( c != nullptr && c->world() != nullptr ) ?
                                       c->world() : here.world();
    if( c == nullptr || rt == nullptr || rt->controls() == nullptr ||
        !rt->controls()->controlled( *c ) ) {
        return false;
    }
    // Monsters and npcs are completely ignored here, should they?
    for( int tries = 0; tries < 10; tries++ ) {
        tripoint_bub_ms monp{ p };
        if( ccb::sim::random::chance( rt,  2 ) ) {
            monp.x() = p.x() + ccb::sim::random::range( rt,  -5, +5 );
            monp.y() = p.y() + ( ccb::sim::random::chance( rt,  2 ) ? -5 : +5 );
        } else {
            monp.x() = p.x() + ( ccb::sim::random::chance( rt,  2 ) ? -5 : +5 );
            monp.y() = p.y() + ccb::sim::random::range( rt,  -5, +5 );
        }
        if( !here.sees( monp, p, 10 ) ) {
            continue;
        }
        if( monster *const spawned = ccb::domains::game::place_critter_at( *rt, mon_shadow, monp ) ) {
            spawned->add_msg_if_npc( m_warning, _( "A shadow forms nearby." ) );
            spawned->reset_special_rng( "DISAPPEAR" );
            here.remove_trap( p );
            break;
        }
    }
    return true;
}

bool map_regen( map &here, const tripoint_bub_ms &p, Creature *c, item * )
{
    if( c == nullptr ) {
        return false;
    }
    return c->on_map_regen_trap( here, p );
}

bool drain( map &here, const tripoint_bub_ms &, Creature *c, item * )
{
    if( c != nullptr ) {
        c->add_msg_if_player( m_bad, _( "You feel your life force sapping away." ) );
        c->apply_life_drain_trap();
        c->check_dead_state( &here );
        return true;
    }
    return false;
}

bool cast_spell( map &here, const tripoint_bub_ms &p, Creature *critter, item * )
{
    trap tr = here.tr_at( p );
    npc dummy;
    dummy.bind_world( here.world() );
    const spell trap_spell = critter == nullptr ? tr.spell_data.get_spell() :
                             tr.spell_data.get_spell( *critter, 0 );
    if( !tr.has_flag( json_flag_UNCONSUMED ) ) {
        here.remove_trap( p );
    }
    if( critter != nullptr && tr.has_flag( json_flag_PROXIMITY ) ) {
        // remove all traps in 3-3 area area
        for( int x = p.x() - 1; x <= p.x() + 1; x++ ) {
            for( int y = p.y() - 1; y <= p.y() + 1; y++ ) {
                tripoint_bub_ms pt( x, y, p.z() );
                if( here.tr_at( pt ).loadid == tr.loadid ) {
                    here.remove_trap( pt );
                }
            }
        }
    }
    // we remove the trap before casting the spell because otherwise if we teleport we might be elsewhere at the end and p is no longer valid
    trap_spell.cast_all_effects( dummy, critter != nullptr ? critter->pos_bub() : p );
    if( here.world() != nullptr && here.world()->primary_character() != nullptr ) {
        trap_spell.make_sound( p, here.world()->player() );
    } else {
        trap_spell.make_sound( p, dummy );
    }
    return true;
}

bool snake( map &here, const tripoint_bub_ms &p, Creature *, item * )
{
    //~ the sound a snake makes
    sounds::sound( here.world(), p, 10, sounds::sound_t::movement, _( "ssssssss" ), false, "misc",
                   "snake_hiss" );
    if( ccb::sim::random::chance( here.world(),  6 ) ) {
        here.remove_trap( p );
    }
    if( here.world() != nullptr && ccb::sim::random::chance( here.world(),  3 ) ) {
        for( int tries = 0; tries < 10; tries++ ) {
            tripoint_bub_ms monp{ p };
            if( ccb::sim::random::chance( here.world(),  2 ) ) {
                monp.x() = p.x() + ccb::sim::random::range( here.world(),  -5, +5 );
                monp.y() = p.y() + ( ccb::sim::random::chance( here.world(),  2 ) ? -5 : +5 );
            } else {
                monp.x() = p.x() + ( ccb::sim::random::chance( here.world(),  2 ) ? -5 : +5 );
                monp.y() = p.y() + ccb::sim::random::range( here.world(),  -5, +5 );
            }
            if( !here.sees( monp, p, 10 ) ) {
                continue;
            }
            if( monster *const spawned = ccb::domains::game::place_critter_at( *here.world(), mon_shadow_snake,
                                         monp ) ) {
                spawned->add_msg_if_npc( m_warning, _( "A shadowy snake forms nearby." ) );
                spawned->reset_special_rng( "DISAPPEAR" );
                here.remove_trap( p );
                break;
            }
        }
    }
    return true;
}

bool dummy_trap( map &, const tripoint_bub_ms &, Creature *, item * )
{
    return true;
}

using trap_map_fn = bool ( * )( map &, const tripoint_bub_ms &, Creature *, item * );

// STEP3-LEGACY-WRAPPER
bool apply( const trap_map_fn fn, const tripoint_bub_ms &p, Creature *c, item *i )
{
    map &here = ( c != nullptr && c->world() != nullptr && c->world()->active_map_context() != nullptr ) ?
                c->world()->current_map() : g->runtime().current_map();
    return fn( here, p, c, i );
}

} // namespace impl
} // namespace

bool trapfunc::none( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::none, p, c, i );
}
bool trapfunc::bubble( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::bubble, p, c, i );
}
bool trapfunc::thin_ice( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::thin_ice, p, c, i );
}
bool trapfunc::thick_ice( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::thick_ice, p, c, i );
}
bool trapfunc::glass( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::glass, p, c, i );
}
bool trapfunc::cot( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::cot, p, c, i );
}
bool trapfunc::beartrap( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::beartrap, p, c, i );
}
bool trapfunc::board( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::board, p, c, i );
}
bool trapfunc::caltrops( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::caltrops, p, c, i );
}
bool trapfunc::caltrops_glass( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::caltrops_glass, p, c, i );
}
bool trapfunc::eocs( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::eocs, p, c, i );
}
bool trapfunc::tripwire( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::tripwire, p, c, i );
}
bool trapfunc::crossbow( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::crossbow, p, c, i );
}
bool trapfunc::shotgun( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::shotgun, p, c, i );
}
bool trapfunc::blade( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::blade, p, c, i );
}
bool trapfunc::snare_light( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::snare_light, p, c, i );
}
bool trapfunc::snare_heavy( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::snare_heavy, p, c, i );
}
bool trapfunc::snare_species( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::snare_species, p, c, i );
}
bool trapfunc::landmine( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::landmine, p, c, i );
}
bool trapfunc::boobytrap( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::boobytrap, p, c, i );
}
bool trapfunc::goo( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::goo, p, c, i );
}
bool trapfunc::dissector( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::dissector, p, c, i );
}
bool trapfunc::pit( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::pit, p, c, i );
}
bool trapfunc::pit_spikes( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::pit_spikes, p, c, i );
}
bool trapfunc::pit_glass( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::pit_glass, p, c, i );
}
bool trapfunc::lava( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::lava, p, c, i );
}
bool trapfunc::sinkhole( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::sinkhole, p, c, i );
}
bool trapfunc::temple_flood( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::temple_flood, p, c, i );
}
bool trapfunc::temple_toggle( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::temple_toggle, p, c, i );
}
bool trapfunc::glow( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::glow, p, c, i );
}
bool trapfunc::hum( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::hum, p, c, i );
}
bool trapfunc::shadow( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::shadow, p, c, i );
}
bool trapfunc::map_regen( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::map_regen, p, c, i );
}
bool trapfunc::drain( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::drain, p, c, i );
}
bool trapfunc::cast_spell( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::cast_spell, p, c, i );
}
bool trapfunc::snake( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::snake, p, c, i );
}
bool trapfunc::dummy_trap( const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::apply( impl::dummy_trap, p, c, i );
}

bool trapfunc::invoke( const trap_function &fn, map &here, const tripoint_bub_ms &pos,
                       Creature *creature, item *triggering_item )
{
    using trap_raw_fn = bool ( * )( const tripoint_bub_ms &, Creature *, item * );
    static const std::unordered_map<trap_raw_fn, impl::trap_map_fn> map_dispatch = {{
            { trapfunc::none, impl::none },
            { trapfunc::bubble, impl::bubble },
            { trapfunc::thin_ice, impl::thin_ice },
            { trapfunc::thick_ice, impl::thick_ice },
            { trapfunc::glass, impl::glass },
            { trapfunc::cot, impl::cot },
            { trapfunc::beartrap, impl::beartrap },
            { trapfunc::board, impl::board },
            { trapfunc::caltrops, impl::caltrops },
            { trapfunc::caltrops_glass, impl::caltrops_glass },
            { trapfunc::eocs, impl::eocs },
            { trapfunc::tripwire, impl::tripwire },
            { trapfunc::crossbow, impl::crossbow },
            { trapfunc::shotgun, impl::shotgun },
            { trapfunc::blade, impl::blade },
            { trapfunc::snare_light, impl::snare_light },
            { trapfunc::snare_heavy, impl::snare_heavy },
            { trapfunc::snare_species, impl::snare_species },
            { trapfunc::landmine, impl::landmine },
            { trapfunc::boobytrap, impl::boobytrap },
            { trapfunc::goo, impl::goo },
            { trapfunc::dissector, impl::dissector },
            { trapfunc::pit, impl::pit },
            { trapfunc::pit_spikes, impl::pit_spikes },
            { trapfunc::pit_glass, impl::pit_glass },
            { trapfunc::lava, impl::lava },
            { trapfunc::sinkhole, impl::sinkhole },
            { trapfunc::temple_flood, impl::temple_flood },
            { trapfunc::temple_toggle, impl::temple_toggle },
            { trapfunc::glow, impl::glow },
            { trapfunc::hum, impl::hum },
            { trapfunc::shadow, impl::shadow },
            { trapfunc::map_regen, impl::map_regen },
            { trapfunc::drain, impl::drain },
            { trapfunc::cast_spell, impl::cast_spell },
            { trapfunc::snake, impl::snake },
            { trapfunc::dummy_trap, impl::dummy_trap }
        }};
    if( const trap_raw_fn *const raw = fn.target<trap_raw_fn>() ) {
        const auto iter = map_dispatch.find( *raw );
        if( iter != map_dispatch.end() ) {
            return iter->second( here, pos, creature, triggering_item );
        }
    }
    return fn( pos, creature, triggering_item );
}

/**
 * Takes the name of a trap function and returns a function pointer to it.
 * @param function_name The name of the trapfunc function to find.
 * @return A function object with a pointer to the matched function,
 *         or to trapfunc::none if there is no match.
 */
const trap_function &trap_function_from_string( const std::string &function_name )
{
    static const std::unordered_map<std::string, trap_function> funmap = {{
            { "none", trapfunc::none },
            { "bubble", trapfunc::bubble },
            { "glass", trapfunc::glass },
            { "cot", trapfunc::cot },
            { "beartrap", trapfunc::beartrap },
            { "board", trapfunc::board },
            { "caltrops", trapfunc::caltrops },
            { "caltrops_glass", trapfunc::caltrops_glass },
            { "eocs", trapfunc::eocs },
            { "tripwire", trapfunc::tripwire },
            { "crossbow", trapfunc::crossbow },
            { "shotgun", trapfunc::shotgun },
            { "blade", trapfunc::blade },
            { "snare_light", trapfunc::snare_light },
            { "snare_heavy", trapfunc::snare_heavy },
            { "snare_species", trapfunc::snare_species },
            { "landmine", trapfunc::landmine },
            { "goo", trapfunc::goo },
            { "dissector", trapfunc::dissector },
            { "sinkhole", trapfunc::sinkhole },
            { "pit", trapfunc::pit },
            { "pit_spikes", trapfunc::pit_spikes },
            { "pit_glass", trapfunc::pit_glass },
            { "thick_ice", trapfunc::thick_ice },
            { "thin_ice", trapfunc::thin_ice },
            { "lava", trapfunc::lava },
            { "boobytrap", trapfunc::boobytrap },
            { "temple_flood", trapfunc::temple_flood },
            { "temple_toggle", trapfunc::temple_toggle },
            { "glow", trapfunc::glow },
            { "hum", trapfunc::hum },
            { "shadow", trapfunc::shadow },
            { "map_regen", trapfunc::map_regen },
            { "drain", trapfunc::drain },
            { "spell", trapfunc::cast_spell },
            { "snake", trapfunc::snake },
            { "dummy_trap", trapfunc::dummy_trap }
        }
    };

    const auto iter = funmap.find( function_name );
    if( iter != funmap.end() ) {
        return iter->second;
    }

    debugmsg( "Could not find a trapfunc function matching '%s'!", function_name );
    static const trap_function null_fun = trapfunc::none;
    return null_fun;
}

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

void Character::on_pit_fall_trap( const tripoint_bub_ms &, const float eff )
{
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
    const ret_val<void> has_colliding_vehicle = run_mapgen_update_func( regen_mapgen, omt_pos, {},
            nullptr, false );
    if( !has_colliding_vehicle.success() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "trapfunc::map_regen_collision",
            string_format( _( "Failed to generate the new map, probably due to collision with %s vehicle/appliance." ),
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
