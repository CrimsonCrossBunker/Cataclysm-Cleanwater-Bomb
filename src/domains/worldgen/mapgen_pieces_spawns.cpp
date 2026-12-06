#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <climits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/debug.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/systems/generic_factory.h"
#include "domains/map/map_iterator.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/map/tileray.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_vehicle_ops.h"

namespace
{

map *bubble_map_or_null( const map &m )
{
    return m.world() != nullptr ? m.world()->primary_map() : nullptr;
}

/**
 * Place an NPC.
 * "class": the npc class, see @ref map::place_npc
 */
class jmapgen_npc : public jmapgen_piece
{
    public:
        mapgen_value<string_id<npc_template>> npc_class;
        bool target;
        std::vector<trait_id> traits;
        std::string unique_id;
        jmapgen_npc( const npc_template_id &id, bool mission_target, const std::string &unique )
            : npc_class( id ), target( mission_target ), unique_id( unique ) {}
        jmapgen_npc( const JsonObject &jsi, std::string_view/*context*/ ) :
            npc_class( jsi.get_member( "class" ) )
            , target( jsi.get_bool( "target", false ) ) {
            if( jsi.has_string( "add_trait" ) ) {
                traits.emplace_back();
                jsi.read( "add_trait", traits.back() );
            } else if( jsi.has_array( "add_trait" ) ) {
                jsi.read( "add_trait", traits );
            }
            if( jsi.has_string( "unique_id" ) ) {
                jsi.read( "unique_id", unique_id );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            string_id<npc_template> chosen_id = npc_class.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            if( !unique_id.empty() && dat.m.world() != nullptr &&
                ccb::domains::game::unique_npc_exists( *dat.m.world(), unique_id ) ) {
                add_msg_debug( debugmode::DF_NPC, "NPC with unique id %s already exists.", unique_id );
                return;
            }
            tripoint_bub_ms const dst( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                       dat.zlevel() + z.get( dat.m.world() ) );
            character_id npc_id = dat.m.place_npc( dst.xy(), chosen_id );
            map *const bubble = bubble_map_or_null( dat.m );
            if( bubble != nullptr && bubble->inbounds( dat.m.get_abs( dst ) ) ) {
                dat.m.queue_main_cleanup();
            }
            if( dat.mission() && target ) {
                dat.mission()->set_target_npc_id( npc_id );
            }
            npc *p = ( dat.m.world() != nullptr && dat.m.world()->creatures() != nullptr ) ?
                     dat.m.world()->creatures()->find_npc( npc_id ) : nullptr;
            if( p != nullptr ) {
                for( const trait_id &new_trait : traits ) {
                    p->set_mutation( new_trait );
                }
                if( !unique_id.empty() ) {
                    p->set_unique_id( unique_id );
                }
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            npc_class.check( oter_name, parameters );
        }
};

/**
 * Place spawn points for a monster group (actual monster spawning is done later).
 */
class jmapgen_monster_group : public jmapgen_piece
{
    public:
        mapgen_value<mongroup_id> id;
        float density;
        jmapgen_int chance;
        jmapgen_monster_group( const JsonObject &jsi, std::string_view/*context*/ ) :
            id( jsi.get_member( "monster" ) )
            , density( jsi.get_float( "density", -1.0f ) )
            , chance( jsi, "chance", 1, 1 ) {
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            mongroup_id chosen_id = id.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            dat.m.place_spawns( chosen_id, chance.get( dat.m.world() ), point_bub_ms( x.val, y.val ),
                                point_bub_ms( x.valmax, y.valmax ), dat.zlevel() + z.get( dat.m.world() ),
                                density == -1.0f ? dat.monster_density() : density );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

} // namespace

/**
 * Place spawn points for a specific monster.
 */
class jmapgen_monster : public jmapgen_piece
{
    public:
        weighted_int_list<mapgen_value<mtype_id>> ids;
        mapgen_value<mongroup_id> m_id;
        jmapgen_int chance;
        jmapgen_int pack_size;
        bool one_or_none;
        bool friendly;
        std::optional<translation> name = std::nullopt;
        std::string random_name_str;
        bool target;
        bool use_pack_size;
        struct spawn_data data;
        jmapgen_monster( const mongroup_id &group, const jmapgen_int &pack, bool single,
                         bool mission_target, const std::optional<translation> &display_name )
            : ids( 100 ), m_id( group ), chance( 100 ), pack_size( pack ), one_or_none( single ),
              friendly( false ), name( display_name ), target( mission_target ), use_pack_size( false ) {}
        jmapgen_monster( const mtype_id &monster, const jmapgen_int &odds, bool single )
            : jmapgen_monster( mongroup_id::NULL_ID(), jmapgen_int( 1 ), single, false, std::nullopt ) {
            ids.add( mapgen_value<mtype_id>( monster ), 100 );
            chance = odds;
        }
        jmapgen_monster( const JsonObject &jsi, std::string_view/*context*/ ) :
            chance( jsi, "chance", 100, 100 )
            , pack_size( jsi, "pack_size", 1, 1 )
            , one_or_none( jsi.get_bool( "one_or_none",
                                         !( jsi.has_member( "repeat" ) ||
                                            jsi.has_member( "pack_size" ) ) ) )
            , friendly( jsi.get_bool( "friendly", false ) )
            , random_name_str( jsi.get_string( "random_name", "" ) )
            , target( jsi.get_bool( "target", false ) )
            , use_pack_size( jsi.get_bool( "use_pack_size", false ) ) {

            {
                translation translated_name;
                if( jsi.read( "name", translated_name ) ) {
                    name.emplace( std::move( translated_name ) );
                } else if( random_name_str == "snippet" ) {
                    debugmsg( "Field \"name\" is missing for random name 'snippet'" );
                }
            }

            ids = weighted_int_list<mapgen_value<mtype_id>>( 100 );

            if( jsi.has_member( "group" ) ) {
                jsi.read( "group", m_id );
            } else if( jsi.has_array( "monster" ) ) {
                ids.deserialize( jsi.get_member( "monster" ) );
            } else {
                mapgen_value<mtype_id> id( jsi.get_member( "monster" ) );
                ids.add( id, 100 );
            }

            std::set<std::string> valid_random_name_strs = { "random", "female", "male", "snippet", "" };
            if( valid_random_name_strs.count( random_name_str ) == 0 ) {
                debugmsg( "Invalid random name '%s'", random_name_str );
            }

            optional( jsi, false, "spawn_data", data );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            for( const std::pair<mapgen_value<mtype_id>, int> &id : ids ) {
                id.first.check( oter_name, parameters );
            }
            m_id.check( oter_name, parameters );
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {

            int raw_odds = chance.get( dat.m.world() );

            int odds_after_density = raw_odds * options_manager::get_option<float>(
                                         dat.m.world() != nullptr ? dat.m.world()->options() : nullptr,
                                         "SPAWN_DENSITY" );
            int max_odds = ( 100 + raw_odds ) / 2;
            float density_multiplier = 1.0f;
            if( odds_after_density > max_odds ) {
                density_multiplier = 1.0f * odds_after_density / max_odds;
                odds_after_density = max_odds;
            }

            int mission_id = -1;
            if( dat.mission() && target ) {
                mission_id = dat.mission()->get_id();
            }

            int spawn_count = roll_remainder( dat.m.world(),  density_multiplier );

            if( one_or_none ) {
                spawn_count = std::min( spawn_count, 1 );
            }
            if( raw_odds == 100 ) {
                spawn_count = std::max( spawn_count, 1 );
            } else {
                if( !ccb::sim::random::ratio( dat.m.world(),  odds_after_density, 100 ) ) {
                    return;
                }
            }

            mongroup_id chosen_group = m_id.get( dat );
            std::optional<std::string> chosen_name = std::nullopt;
            if( !random_name_str.empty() ) {
                if( random_name_str == "female" ) {
                    chosen_name.emplace( SNIPPET.expand( "<female_given_name>", dat.m.world() ) );
                } else if( random_name_str == "male" ) {
                    chosen_name.emplace( SNIPPET.expand( "<male_given_name>", dat.m.world() ) );
                } else if( random_name_str == "random" ) {
                    chosen_name.emplace( SNIPPET.expand( "<given_name>", dat.m.world() ) );
                } else if( random_name_str == "snippet" && name.has_value() ) {
                    chosen_name.emplace( SNIPPET.expand( name.value().translated(), dat.m.world() ) );
                }
            }
            if( !chosen_name.has_value() && name.has_value() ) {
                chosen_name.emplace( name.value().translated() );
            }
            if( !chosen_group.is_null() ) {
                std::vector<MonsterGroupResult> spawn_details =
                    MonsterGroupManager::GetResultFromGroup( chosen_group, nullptr, nullptr, false, nullptr,
                            use_pack_size, dat.m.world() );
                for( const MonsterGroupResult &mgr : spawn_details ) {
                    dat.m.add_spawn( mgr.id, spawn_count * pack_size.get( dat.m.world() ),
                    { x.get( dat.m.world() ), y.get( dat.m.world() ), dat.zlevel() + z.get( dat.m.world() )},
                    friendly, -1, mission_id, chosen_name, data );
                }
            } else if( ids.is_valid() ) {
                mtype_id chosen_type = ids.pick( ccb::sim::random::bits( dat.m.world() ) )->get( dat );
                if( !chosen_type.is_null() ) {
                    dat.m.add_spawn( chosen_type, spawn_count * pack_size.get( dat.m.world() ),
                    { x.get( dat.m.world() ), y.get( dat.m.world() ), dat.zlevel() + z.get( dat.m.world() )},
                    friendly, -1, mission_id, chosen_name, data );
                }
            }
        }
};

namespace
{

/**
 * Place a vehicle.
 */
class jmapgen_vehicle : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        mapgen_value<vgroup_id> type;
        int chance;
        std::vector<units::angle> rotation;
        int fuel;
        int status;
        std::string faction;
        jmapgen_vehicle( const JsonObject &jsi, std::string_view/*context*/ ) :
            type( jsi.get_member( "vehicle" ) )
            , chance( jsi.get_int( "chance", 100 ) )
            , fuel( jsi.get_int( "fuel", -1 ) )
            , status( jsi.get_int( "status", -1 ) ) {
            if( jsi.has_array( "rotation" ) ) {
                for( const JsonValue elt : jsi.get_array( "rotation" ) ) {
                    rotation.push_back( units::from_degrees( elt.get_int() ) );
                }
            } else {
                rotation.push_back( units::from_degrees( jsi.get_int( "rotation", 0 ) ) );
            }

            if( jsi.has_string( "faction" ) ) {
                faction = jsi.get_string( "faction" );
            }
        }
        bool check_depends_on_coords() const override {
            return true;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            if( !ccb::sim::random::ratio( dat.m.world(),  chance, 100 ) ) {
                return;
            }
            vgroup_id chosen_id = type.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            tripoint_bub_ms const dst( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                       dat.zlevel() + z.get( dat.m.world() ) );
            vehicle *veh = dat.m.add_vehicle( chosen_id->pick( dat.m.world() ), dst,
                                              random_entry( dat.m.world(), rotation ),
                                              fuel, static_cast<veh_spawn_status>( status ) );
            if( veh && !faction.empty() ) {
                veh->set_owner( faction_id( faction ) );
            }
            map *const bubble = bubble_map_or_null( dat.m );
            if( bubble != nullptr && bubble->inbounds( dat.m.get_abs( dst ) ) ) {
                dat.m.queue_main_cleanup();
            }
        }

        void check( const std::string &context, const mapgen_parameters &parameters,
                    const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &/*z*/
                  ) const override {
            type.check( context, parameters );

            if( x.val == -1 ) {
                return;
            }

            for( units::angle rot : rotation ) {
                int degrees = ( ( static_cast<int>( to_degrees( rot ) ) % 360 ) + 360 ) % 360;
                for( const vgroup_id &vg_id : type.all_possible_results( parameters ) ) {
                    for( const vproto_id &vp_id : vg_id->all_possible_results() ) {
                        point worst_min( INT_MAX, INT_MAX );
                        point worst_max( INT_MIN, INT_MIN );
                        tileray tdir( rot );
                        for( const vehicle_prototype::part_def &part : vp_id->parts ) {
                            tdir.clear_advance();
                            tdir.advance( part.pos.x() );
                            point d( tdir.dx() + tdir.ortho_dx( part.pos.y() ),
                                     tdir.dy() + tdir.ortho_dy( part.pos.y() ) );
                            worst_min.x = std::min( worst_min.x, d.x );
                            worst_max.x = std::max( worst_max.x, d.x );
                            worst_min.y = std::min( worst_min.y, d.y );
                            worst_max.y = std::max( worst_max.y, d.y );
                        }
                        point new_min = worst_min + point( x.val, y.val );
                        point new_max = worst_max + point( x.valmax, y.valmax );

                        cube_direction bad_dir = cube_direction::last;
                        std::string extreme_coord;
                        if( new_min.x < 0 ) {
                            bad_dir = cube_direction::west;
                            extreme_coord = string_format(
                                                "x = %d (should be at least 0)", new_min.x );
                        } else if( new_max.x >= 24 ) {
                            bad_dir = cube_direction::east;
                            extreme_coord = string_format(
                                                "x = %d (should be at most 23)", new_max.x );
                        } else if( new_min.y < 0 ) {
                            bad_dir = cube_direction::north;
                            extreme_coord = string_format(
                                                "y = %d (should be at least 0)", new_min.y );
                        } else if( new_max.y >= 24 ) {
                            bad_dir = cube_direction::south;
                            extreme_coord = string_format(
                                                "y = %d (should be at most 23)", new_max.y );
                        } else {
                            continue;
                        }
                        debugmsg( "In %s, vehicle placement at x:[%d,%d], y:[%d,%d]: "
                                  "potential placement of vehicle out of bounds.  "
                                  "At rotation %d the vehicle "
                                  "[vgroup_id %s; vproto_id %s] extends too far %s, "
                                  "reaching coordinate %s",
                                  context, x.val, x.valmax, y.val, y.valmax, degrees,
                                  vg_id.str(), vp_id.str(),
                                  io::enum_to_string( bad_dir ), extreme_coord );
                        return;
                    }
                }
            }
        }
};

/**
 * Removes vehicles
 */
class jmapgen_remove_vehicles : public jmapgen_piece
{
    public:
        std::vector<vproto_id> vehicles_to_remove;
        jmapgen_remove_vehicles( const JsonObject &jo, std::string_view/*context*/ ) {
            for( std::string vehicle_prototype_id : jo.get_string_array( "vehicles" ) ) {
                vehicles_to_remove.emplace_back( vehicle_prototype_id );
            }
        }
        mapgen_phase phase() const override {
            return mapgen_phase::removal;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms start( int( x.val ), int( y.val ), dat.zlevel() + z.get( dat.m.world() ) );
            const tripoint_bub_ms end( int( x.valmax ), int( y.valmax ),
                                       dat.zlevel() + z.get( dat.m.world() ) );
            const tripoint_range<tripoint_bub_ms> range = tripoint_range<tripoint_bub_ms>( start, end );
            auto is_in_vehicles_to_remove = [&]( vproto_id & vproto ) -> bool {
                return std::find( vehicles_to_remove.begin(), vehicles_to_remove.end(), vproto ) != vehicles_to_remove.end();
            };
            map *const bubble = bubble_map_or_null( dat.m );
            for( const tripoint_bub_ms &p : range ) {
                optional_vpart_position vp = dat.m.veh_at( p );
                if( vp && ( vehicles_to_remove.empty() || is_in_vehicles_to_remove( vp->vehicle().type ) ) ) {
                    if( bubble != nullptr ) {
                        ccb::domains::maps::remove_vehicle_from_cache( *bubble, &vp->vehicle(), start.z(), end.z() );
                    }
                    dat.m.destroy_vehicle( &vp->vehicle() );
                }
            }
        }
};

class jmapgen_remove_npcs : public jmapgen_piece
{
    public:
        std::string npc_class;
        std::string unique_id;
        jmapgen_remove_npcs( const npc_template_id &id, const std::string &unique )
            : npc_class( id.str() ), unique_id( unique ) {}
        jmapgen_remove_npcs( const JsonObject &jsi, std::string_view /*context*/ ) {
            optional( jsi, false, "class", npc_class );
            optional( jsi, false, "unique_id", unique_id );
        }
        void apply( const mapgendata &dat, const jmapgen_int & /*x*/, const jmapgen_int & /*y*/,
                    const jmapgen_int &z,
                    const std::string & /*context*/ ) const override {
            tripoint_abs_omt omt_pos = project_to<coords::omt>( dat.m.get_abs_sub() );
            omt_pos.z() += z.get( dat.m.world() );
            if( dat.m.world() == nullptr || dat.m.world()->overmaps() == nullptr ) {
                return;
            }
            overmapbuffer &omb = *dat.m.world()->overmaps();
            for( auto const &npc : omb.get_npcs_near_omt(
                     omt_pos, 0 ) ) {
                if( !npc->is_dead() &&
                    ( npc_class.empty() || npc->idz == string_id<npc_template>( npc_class ) ) &&
                    ( unique_id.empty() || unique_id == npc->get_unique_id() ) ) {
                    omb.remove_npc( npc->getID() );
                    if( !unique_id.empty() ) {
                        ccb::domains::game::unique_npc_despawn( *dat.m.world(), unique_id );
                    }
                    map *const bubble = bubble_map_or_null( dat.m );
                    if( bubble != nullptr && bubble->inbounds( npc->pos_abs() ) ) {
                        ccb::domains::game::remove_npc( *dat.m.world(), npc->getID() );
                        if( Character *const u = dat.m.world()->primary_avatar() ) {
                            if( ccb::domains::character::has_player_session( *u ) ) {
                                ccb::domains::character::get_mon_visible( *u ).remove_npc( npc.get() );
                            }
                        }
                    }
                }
            }
        }
};

// Removes furniture, traps, vehicles, items, fields, graffiti
class jmapgen_remove_all : public jmapgen_piece
{
    public:
        jmapgen_remove_all( const JsonObject &/*jo*/, std::string_view/*context*/ ) {
        }
        mapgen_phase phase() const override {
            return mapgen_phase::removal;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {

            const tripoint_bub_ms start = tripoint_bub_ms( int( x.val ), int( y.val ),
                                          dat.zlevel() + z.get( dat.m.world() ) );
            const tripoint_bub_ms end = tripoint_bub_ms( int( x.valmax ), int( y.valmax ),
                                        dat.zlevel() + z.get( dat.m.world() ) );
            for( const tripoint_bub_ms &p : tripoint_range<tripoint_bub_ms>( start, end ) ) {
                dat.m.furn_clear( p );
                dat.m.i_clear( p );
                dat.m.remove_trap( p );
                dat.m.clear_fields( p );
                dat.m.delete_graffiti( p );
                if( optional_vpart_position vp = dat.m.veh_at( p ) ) {
                    map *const bubble = bubble_map_or_null( dat.m );

                    if( bubble != nullptr && bubble->inbounds( dat.m.get_abs( start ) ) ) {
                        ccb::domains::maps::remove_vehicle_from_cache( *bubble, &vp->vehicle(), start.z(), end.z() );
                    }
                    dat.m.destroy_vehicle( &vp->vehicle() );
                }
            }
        }
};

} // namespace

namespace ccb::internal::mapgen_split
{

void load_spawn_object( jmapgen_objects &objects, const JsonObject &jo,
                        const std::string &member_name, const std::string &context )
{
    if( member_name == "place_remove_all" ) {
        objects.load_objects<jmapgen_remove_all>( jo, member_name, context );
    } else if( member_name == "place_npcs" ) {
        objects.load_objects<jmapgen_npc>( jo, member_name, context );
    } else if( member_name == "place_monsters" ) {
        objects.load_objects<jmapgen_monster_group>( jo, member_name, context );
    } else if( member_name == "place_vehicles" ) {
        objects.load_objects<jmapgen_vehicle>( jo, member_name, context );
    } else if( member_name == "remove_vehicles" ) {
        objects.load_objects<jmapgen_remove_vehicles>( jo, member_name, context );
    } else if( member_name == "remove_npcs" ) {
        objects.load_objects<jmapgen_remove_npcs>( jo, member_name, context );
    } else if( member_name == "place_monster" ) {
        objects.load_objects<jmapgen_monster>( jo, member_name, context );
    }
}

void load_spawn_palette( mapgen_palette &pal, const JsonObject &jo,
                         const std::string &member_name, const std::string &context )
{
    if( member_name == "npcs" ) {
        pal.load_place_mapings<jmapgen_npc>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "monsters" ) {
        pal.load_place_mapings<jmapgen_monster_group>(
            jo, member_name, pal.format_placings, context );
    } else if( member_name == "vehicles" ) {
        pal.load_place_mapings<jmapgen_vehicle>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "remove_vehicles" ) {
        pal.load_place_mapings<jmapgen_remove_vehicles>(
            jo, member_name, pal.format_placings, context );
    } else if( member_name == "remove_all" ) {
        pal.load_place_mapings<jmapgen_remove_all>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "monster" ) {
        pal.load_place_mapings<jmapgen_monster>( jo, member_name, pal.format_placings, context );
    }
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_monster_group(
    const mongroup_id &group, const jmapgen_int &pack_size, bool one_or_none,
    bool mission_target, const std::optional<translation> &name )
{
    return make_shared_fast<jmapgen_monster>(
               group, pack_size, one_or_none, mission_target, name );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_monster(
    const mtype_id &monster, const jmapgen_int &chance, bool one_or_none )
{
    return make_shared_fast<jmapgen_monster>( monster, chance, one_or_none );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_npc(
    const npc_template_id &id, bool mission_target, const std::string &unique_id )
{
    return make_shared_fast<jmapgen_npc>( id, mission_target, unique_id );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_remove_npcs(
    const npc_template_id &id, const std::string &unique_id )
{
    return make_shared_fast<jmapgen_remove_npcs>( id, unique_id );
}

bool is_jmapgen_vehicle_piece( const jmapgen_piece *piece )
{
    return typeid( *piece ) == typeid( jmapgen_vehicle );
}

} // namespace ccb::internal::mapgen_split
