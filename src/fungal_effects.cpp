#include "fungal_effects.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>

#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_action_guard.h"
#include "mp_actor_binding.h"
#include "mp_client_conn.h"
#include "safe_reference.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "field_type.h"
#include "game.h"
#include "item.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "player_control.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "translations.h"
#include "type_id.h"

static const efftype_id effect_spores( "spores" );
static const efftype_id effect_stunned( "stunned" );

static const furn_str_id furn_f_flower_fungal( "f_flower_fungal" );
static const furn_str_id furn_f_fungal_clump( "f_fungal_clump" );
static const furn_str_id furn_f_fungal_mass( "f_fungal_mass" );

static const itype_id itype_fungal_seeds( "fungal_seeds" );

static const mtype_id mon_fungal_blossom( "mon_fungal_blossom" );
static const mtype_id mon_spore( "mon_spore" );

static const skill_id skill_melee( "melee" );

static const species_id species_FUNGUS( "FUNGUS" );

static const ter_str_id ter_t_fungus( "t_fungus" );
static const ter_str_id ter_t_fungus_floor_in( "t_fungus_floor_in" );
static const ter_str_id ter_t_fungus_floor_out( "t_fungus_floor_out" );
static const ter_str_id ter_t_fungus_floor_sup( "t_fungus_floor_sup" );
static const ter_str_id ter_t_fungus_mound( "t_fungus_mound" );
static const ter_str_id ter_t_fungus_wall( "t_fungus_wall" );
static const ter_str_id ter_t_marloss( "t_marloss" );
static const ter_str_id ter_t_marloss_tree( "t_marloss_tree" );
static const ter_str_id ter_t_shrub_fungal( "t_shrub_fungal" );
static const ter_str_id ter_t_tree_fungal( "t_tree_fungal" );
static const ter_str_id ter_t_tree_fungal_young( "t_tree_fungal_young" );

static const trait_id trait_TAIL_CATTLE( "TAIL_CATTLE" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

namespace
{
bool fungal_player( const Creature &who )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    return rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( who );
}

ccb::sim::WorldRuntime *resolve_fungal_world( const Creature *origin )
{
    ccb::sim::WorldRuntime *const wr =
        ( origin != nullptr && origin->world() != nullptr &&
          origin->world()->active_map_context() != nullptr ) ?
        origin->world() :
        // WAVE2-CROSS-SHARD: pending farming.cpp, map_bash_execute.cpp, iexamine_plants_farming.cpp (+ tests/plant_test.cpp)
        ( g != nullptr ? &g->runtime() : nullptr );
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return nullptr;
    }
    return wr;
}

void spread_fungus_one_tile_on_map( map &here, const tripoint_bub_ms &p, const int growth )
{
    bool converted = false;
    // Terrain conversion
    if( here.has_flag_ter( ter_furn_flag::TFLAG_DIGGABLE, p ) ) {
        if( ccb::sim::random::ratio( here.world(),  growth * 10, 100 ) ) {
            here.ter_set( p, ter_t_fungus );
            converted = true;
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_FLAT, p ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_INDOORS, p ) ) {
            if( ccb::sim::random::ratio( here.world(),  growth * 10, 500 ) ) {
                here.ter_set( p, ter_t_fungus_floor_in );
                converted = true;
            }
        } else if( here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p ) ) {
            if( ccb::sim::random::ratio( here.world(),  growth * 10, 1000 ) ) {
                here.ter_set( p, ter_t_fungus_floor_sup );
                converted = true;
            }
        } else {
            if( ccb::sim::random::ratio( here.world(),  growth * 10, 2500 ) ) {
                here.ter_set( p, ter_t_fungus_floor_out );
                converted = true;
            }
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_SHRUB, p ) ) {
        if( ccb::sim::random::ratio( here.world(),  growth * 10, 200 ) ) {
            here.ter_set( p, ter_t_shrub_fungal );
            converted = true;
        } else if( ccb::sim::random::ratio( here.world(),  growth, 1000 ) ) {
            here.ter_set( p, ter_t_marloss );
            converted = true;
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, p ) ) {
        if( ccb::sim::random::ratio( here.world(),  growth * 10, 150 ) ) {
            here.ter_set( p, ter_t_fungus_mound );
            converted = true;
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_YOUNG, p ) ) {
        if( ccb::sim::random::ratio( here.world(),  growth * 10, 500 ) ) {
            if( here.get_field_intensity( p, fd_fungal_haze ) != 0 ) {
                if( ccb::sim::random::ratio( here.world(),  growth * 10, 800 ) ) { // young trees are vulnerable
                    here.ter_set( p, ter_t_fungus );
                    if( here.world() != nullptr &&
                        ccb::domains::game::place_critter_at( *here.world(), mon_fungal_blossom, p ) ) {
                        add_msg_if_player_sees( here.world(), p, m_warning,
                                                _( "The young tree blooms forth into a fungal blossom!" ) );
                    }
                } else if( ccb::sim::random::ratio( here.world(),  growth * 10, 400 ) ) {
                    here.ter_set( p, ter_t_marloss_tree );
                }
            } else {
                here.ter_set( p, ter_t_tree_fungal_young );
            }
            converted = true;
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_TREE, p ) ) {
        if( ccb::sim::random::chance( here.world(),  10 ) ) {
            if( here.get_field_intensity( p, fd_fungal_haze ) != 0 ) {
                if( ccb::sim::random::ratio( here.world(),  growth * 10, 100 ) ) {
                    here.ter_set( p, ter_t_fungus );
                    if( here.world() != nullptr &&
                        ccb::domains::game::place_critter_at( *here.world(), mon_fungal_blossom, p ) ) {
                        add_msg_if_player_sees( here.world(), p, m_warning,
                                                _( "The tree blooms forth into a fungal blossom!" ) );
                    }
                } else if( ccb::sim::random::ratio( here.world(),  growth * 10, 600 ) ) {
                    here.ter_set( p, ter_t_marloss_tree );
                }
            } else {
                here.ter_set( p, ter_t_tree_fungal );
            }
            converted = true;
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_WALL, p ) &&
               here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ) {
        if( ccb::sim::random::ratio( here.world(),  growth * 10, 5000 ) ) {
            here.ter_set( p, ter_t_fungus_wall );
            converted = true;
        }
    }
    // Furniture conversion
    if( converted ) {
        if( here.has_flag( ter_furn_flag::TFLAG_FLOWER, p ) ) {
            here.furn_set( p, furn_f_flower_fungal );
        } else if( here.has_flag( ter_furn_flag::TFLAG_ORGANIC, p ) ) {
            if( here.furn( p ).obj().movecost == -10 ) {
                here.furn_set( p, furn_f_fungal_mass );
            } else {
                here.furn_set( p, furn_f_fungal_clump );
            }
        } else if( here.has_flag( ter_furn_flag::TFLAG_PLANT, p ) ) {
            // Replace the (already existing) seed
            // Can't use item_stack::only_item() since there might be fertilizer
            map_stack items = here.i_at( p );
            const map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.is_seed();
            } );
            if( seed == items.end() || !seed->is_seed() ) {
                DebugLog( D_ERROR, DC_ALL ) << "No seed item in the PLANT terrain at position " <<
                                            p.to_string_writable();
            } else {
                *seed = item( itype_fungal_seeds, calendar::now( here.world() ) );
            }
        }
    }
}

void spread_fungus_on_map( map &here, const tripoint_bub_ms &p )
{
    int growth = 1;
    for( const tripoint_bub_ms &tmp : here.points_in_radius( p, 1 ) ) {
        if( tmp == p ) {
            continue;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_FUNGUS, tmp ) ) {
            growth += 1;
        }
    }

    if( !here.has_flag_ter( ter_furn_flag::TFLAG_FUNGUS, p ) ) {
        spread_fungus_one_tile_on_map( here, p, growth );
    } else {
        // Everything is already fungus
        if( growth == 9 ) {
            return;
        }
        for( const tripoint_bub_ms &dest : here.points_in_radius( p, 1 ) ) {
            // One spread on average
            if( !here.has_flag( ter_furn_flag::TFLAG_FUNGUS, dest ) &&
                ccb::sim::random::chance( here.world(),  9 - growth ) ) {
                //growth chance is 100 in X simplified
                spread_fungus_one_tile_on_map( here, dest, 10 );
            }
        }
    }
}

void fungalize_on_map( map &here, ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                       Creature *origin, double spore_chance )
{
    const auto context = here.get_context_reference();
    const safe_reference<Creature> origin_reference = origin ? origin->get_safe_reference() :
            safe_reference<Creature>();
    creature_tracker *const ct = wr.creatures();
    Character *player = ct != nullptr ? ct->creature_at<Character>( p ) : nullptr;
    if( player && !fungal_player( *player ) ) {
        player = nullptr; // Preserve ordinary NPC handling until their fungal AI exists.
    }
    if( monster *mon = ( ct != nullptr ? ct->creature_at<monster>( p ) : nullptr ) ) {
        const auto monster_reference = mon->get_safe_reference();
        if( !mon->type->in_species( species_FUNGUS ) ) {
            add_msg_if_player_sees( &wr, p, _( "The %s is covered in tiny spores!" ), mon->name() );
        }
        if( !mon->make_fungus() && context && monster_reference.get() == mon ) {
            // Don't insta-kill non-fungables. Jabberwocks, for example.
            mon->add_effect( effect_stunned, ccb::sim::random::range( here.world(),  1_turns, 3_turns ) );
            if( context && monster_reference.get() == mon && ( !origin || origin_reference ) ) {
                mon->apply_damage( origin_reference.get(), bodypart_id( "torso" ),
                                   ccb::sim::random::range( here.world(),  25, 50 ) );
            }
        }
    } else if( player ) {
        const character_action_guard lifetime( *player );
        ///\EFFECT_DEX increases chance of knocking fungal spores away with your TAIL_CATTLE
        ///\EFFECT_MELEE increases chance of knocking fungal spores away with your TAIL_CATTLE
        if( player->has_trait( trait_TAIL_CATTLE ) &&
            ccb::sim::random::chance( here.world(),
                                      20 - player->get_dex() - player->get_skill_level( skill_melee ) ) ) {
            player->add_msg_if_player(
                _( "The spores land on you, but you quickly swat them off with your tail!" ) );
            return;
        }
        bool hit = false;
        // Keep the native body-part order and random draws for each player.
        for( const auto &part : {
        std::pair<const char *, int> { "head", 4 },
    { "torso", 2 }, { "arm_l", 4 }, { "arm_r", 4 }, { "leg_l", 4 }, { "leg_r", 4 }
         } ) {
            if( !lifetime || !context ) {
                return;
            }
            if( ccb::sim::random::chance( here.world(),  part.second ) ) {
                const bodypart_id bp( part.first );
                hit |= player->add_env_effect( effect_spores, bp, 3, 9_minutes, bp );
            }
        }
        if( hit && lifetime && context ) {
            player->add_msg_if_player( m_warning, _( "You're covered in tiny spores!" ) );
        }
    } else if( ct != nullptr && ct->num_creatures() < 250 &&
               ccb::sim::random::ratio( here.world(),  spore_chance, 1.0 ) ) {
        if( monster *spore = ccb::domains::game::place_critter_at( wr, mon_spore, p ) ) {
            Creature *live_origin = origin_reference.get();
            if( !context || ( origin && !live_origin ) ) {
                return;
            }
            if( live_origin != nullptr ) {
                if( live_origin->monster_type_id().has_value() ) {
                    live_origin->bind_monster_as_ally( *spore );
                } else if( fungal_player( *live_origin ) && live_origin->has_trait( trait_THRESH_MYCUS ) ) {
                    spore->friendly = 1000;
                }
            }
        }
    } else {
        spread_fungus_on_map( here, p );
    }
}
} // namespace

void fungal_effects::fungalize( map &here, const tripoint_bub_ms &p, Creature *origin,
                                double spore_chance )
{
    ccb::sim::WorldRuntime *const wr =
        here.world() != nullptr ? here.world() :
        ( origin != nullptr ? origin->world() : nullptr );
    if( wr == nullptr || ( wr->multiplayer_session() != nullptr &&
                           cata_mp::is_client_mode( *wr->multiplayer_session() ) ) ) {
        return;
    }
    fungalize_on_map( here, *wr, p, origin, spore_chance );
}

void fungal_effects::fungalize( const tripoint_bub_ms &p, Creature *origin, double spore_chance )
{
    ccb::sim::WorldRuntime *const wr = resolve_fungal_world( origin );
    if( wr == nullptr || ( wr->multiplayer_session() != nullptr &&
                           cata_mp::is_client_mode( *wr->multiplayer_session() ) ) ) {
        return;
    }
    fungalize_on_map( wr->current_map(), *wr, p, origin, spore_chance );
}

void fungal_effects::create_spores( map &here, const tripoint_bub_ms &p, Creature *origin )
{
    ccb::sim::WorldRuntime *const wr =
        here.world() != nullptr ? here.world() :
        ( origin != nullptr ? origin->world() : nullptr );
    if( wr == nullptr || ( wr->multiplayer_session() != nullptr &&
                           cata_mp::is_client_mode( *wr->multiplayer_session() ) ) ) {
        return;
    }
    const auto context = here.get_context_reference();
    const safe_reference<Creature> source = origin ? origin->get_safe_reference() :
                                            safe_reference<Creature>();
    std::optional<character_action_guard> character_source;
    if( Character *origin_ch = origin != nullptr ? origin->as_character() : nullptr ) {
        character_source.emplace( *origin_ch, true );
    }
    for( const tripoint_bub_ms &tile : here.points_in_radius( p, 1 ) ) {
        if( !context || ( origin && !source ) || ( character_source && !*character_source ) ) {
            return;
        }
        fungalize_on_map( here, *wr, tile, source.get(), 0.25 );
    }
}

void fungal_effects::create_spores( const tripoint_bub_ms &p, Creature *origin )
{
    ccb::sim::WorldRuntime *const wr = resolve_fungal_world( origin );
    if( wr == nullptr || ( wr->multiplayer_session() != nullptr &&
                           cata_mp::is_client_mode( *wr->multiplayer_session() ) ) ) {
        return;
    }
    create_spores( wr->current_map(), p, origin );
}

void fungal_effects::marlossify( map &here, const tripoint_bub_ms &p )
{
    const ter_t &terrain = here.ter( p ).obj();
    if( ccb::sim::random::chance( here.world(),  25 ) && terrain.movecost != 0 && !here.has_furn( p )
        && !terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER )
        && !terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        here.ter_set( p, ter_t_marloss );
        return;
    }
    for( int i = 0; i < 25; i++ ) {
        bool is_fungi = here.has_flag_ter( ter_furn_flag::TFLAG_FUNGUS, p );
        spread_fungus_on_map( here, p );
        if( is_fungi ) {
            return;
        }
    }
}

void fungal_effects::marlossify( const tripoint_bub_ms &p )
{
    // WAVE2-CROSS-SHARD
    if( g == nullptr || g->runtime().active_map_context() == nullptr ) {
        return;
    }
    marlossify( g->runtime().current_map(), p );
}

void fungal_effects::spread_fungus( map &here, const tripoint_bub_ms &p )
{
    spread_fungus_on_map( here, p );
}

void fungal_effects::spread_fungus( const tripoint_bub_ms &p )
{
    // WAVE2-CROSS-SHARD
    if( g == nullptr || g->runtime().active_map_context() == nullptr ) {
        return;
    }
    spread_fungus_on_map( g->runtime().current_map(), p );
}
