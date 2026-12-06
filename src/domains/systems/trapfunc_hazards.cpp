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


static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_in_pit( "in_pit" );
static const flag_id json_flag_PROXIMITY( "PROXIMITY" );
static const flag_id json_flag_UNCONSUMED( "UNCONSUMED" );
static const itype_id itype_glass_shard( "glass_shard" );
static const itype_id itype_grenade_act( "grenade_act" );
static const itype_id itype_pointy_stick( "pointy_stick" );
static const mtype_id mon_shadow( "mon_shadow" );
static const mtype_id mon_shadow_snake( "mon_shadow_snake" );
static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_floor_green( "t_floor_green" );
static const ter_str_id ter_t_floor_red( "t_floor_red" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_rock_blue( "t_rock_blue" );
static const ter_str_id ter_t_rock_green( "t_rock_green" );
static const ter_str_id ter_t_rock_red( "t_rock_red" );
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


namespace
{
namespace impl
{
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

} // namespace impl
} // namespace


bool trapfunc::landmine( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::landmine( here, p, c, i );
}
bool trapfunc::boobytrap( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::boobytrap( here, p, c, i );
}
bool trapfunc::goo( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::goo( here, p, c, i );
}
bool trapfunc::dissector( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::dissector( here, p, c, i );
}
bool trapfunc::pit( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::pit( here, p, c, i );
}
bool trapfunc::pit_spikes( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::pit_spikes( here, p, c, i );
}
bool trapfunc::pit_glass( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::pit_glass( here, p, c, i );
}
bool trapfunc::lava( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::lava( here, p, c, i );
}
bool trapfunc::sinkhole( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::sinkhole( here, p, c, i );
}
bool trapfunc::temple_flood( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::temple_flood( here, p, c, i );
}
bool trapfunc::temple_toggle( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::temple_toggle( here, p, c, i );
}
bool trapfunc::glow( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::glow( here, p, c, i );
}
bool trapfunc::hum( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::hum( here, p, c, i );
}
bool trapfunc::shadow( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::shadow( here, p, c, i );
}
bool trapfunc::map_regen( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::map_regen( here, p, c, i );
}
bool trapfunc::drain( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::drain( here, p, c, i );
}
bool trapfunc::cast_spell( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::cast_spell( here, p, c, i );
}
bool trapfunc::snake( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::snake( here, p, c, i );
}
bool trapfunc::dummy_trap( map &here, const tripoint_bub_ms &p, Creature *c, item *i )
{
    return impl::dummy_trap( here, p, c, i );
}

