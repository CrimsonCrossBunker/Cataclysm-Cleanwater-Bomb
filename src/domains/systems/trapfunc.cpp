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


static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_immobilization( "immobilization" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_ridden( "ridden" );
static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_bolt_steel( "bolt_steel" );
static const itype_id itype_crossbow( "crossbow" );
static const itype_id itype_light_snare_kit( "light_snare_kit" );
static const itype_id itype_shotgun_d( "shotgun_d" );
static const itype_id itype_shotgun_s( "shotgun_s" );
static const itype_id itype_string_36( "string_36" );
static const trap_str_id tr_shotgun_1( "tr_shotgun_1" );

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

} // namespace impl
} // namespace

bool trapfunc::none( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::none( here, p, c, i );
}
bool trapfunc::bubble( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::bubble( here, p, c, i );
}
bool trapfunc::thin_ice( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::thin_ice( here, p, c, i );
}
bool trapfunc::thick_ice( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::thick_ice( here, p, c, i );
}
bool trapfunc::glass( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::glass( here, p, c, i );
}
bool trapfunc::cot( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::cot( here, p, c, i );
}
bool trapfunc::beartrap( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::beartrap( here, p, c, i );
}
bool trapfunc::board( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::board( here, p, c, i );
}
bool trapfunc::caltrops( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::caltrops( here, p, c, i );
}
bool trapfunc::caltrops_glass( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::caltrops_glass( here, p, c, i );
}
bool trapfunc::eocs( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::eocs( here, p, c, i );
}
bool trapfunc::tripwire( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::tripwire( here, p, c, i );
}
bool trapfunc::crossbow( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::crossbow( here, p, c, i );
}
bool trapfunc::shotgun( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::shotgun( here, p, c, i );
}
bool trapfunc::blade( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::blade( here, p, c, i );
}
bool trapfunc::snare_light( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::snare_light( here, p, c, i );
}
bool trapfunc::snare_heavy( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::snare_heavy( here, p, c, i );
}
bool trapfunc::snare_species( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::snare_species( here, p, c, i );
}

bool trapfunc::invoke( const trap_function &fn, map &here, const tripoint_bub_ms &pos,
                       Creature *creature, item *triggering_item )
{
    return fn( here, pos, creature, triggering_item );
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

