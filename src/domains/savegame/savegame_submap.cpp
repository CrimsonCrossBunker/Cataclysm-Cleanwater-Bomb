#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/items/active_item_cache.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mtype.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"

static const itype_id itype_rock( "rock" );
static const itype_id itype_steel_chunk( "steel_chunk" );

static const ter_str_id ter_t_ash( "t_ash" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_pwr_sb_support_l( "t_pwr_sb_support_l" );
static const ter_str_id ter_t_pwr_sb_switchgear_l( "t_pwr_sb_switchgear_l" );
static const ter_str_id ter_t_pwr_sb_switchgear_s( "t_pwr_sb_switchgear_s" );
static const ter_str_id ter_t_rubble( "t_rubble" );
static const ter_str_id ter_t_support_l( "t_support_l" );
static const ter_str_id ter_t_switchgear_l( "t_switchgear_l" );
static const ter_str_id ter_t_switchgear_s( "t_switchgear_s" );
static const ter_str_id ter_t_wreckage( "t_wreckage" );

namespace
{

void store_submap_metadata(
    JsonOut &jsout, const submap &sm,
    const std::map<point_sm_ms, ter_id> &original_terrain,
    const std::map<point_sm_ms, computer> &computers )
{
    jsout.member( "cosmetics" );
    jsout.start_array();
    for( const submap::cosmetic_t &cosm : sm.cosmetics ) {
        jsout.start_array();
        jsout.write( cosm.pos.x() );
        jsout.write( cosm.pos.y() );
        jsout.write( cosm.type );
        jsout.write( cosm.str );
        jsout.end_array();
    }
    jsout.end_array();

    jsout.member( "phase_reverts" );
    jsout.start_array();
    for( const auto &entry : original_terrain ) {
        jsout.start_array();
        jsout.write( entry.first.x() );
        jsout.write( entry.first.y() );
        jsout.write( entry.second.obj().id.str() );
        jsout.end_array();
    }
    jsout.end_array();

    jsout.member( "spawns" );
    jsout.start_array();
    for( const spawn_point &elem : sm.spawns ) {
        jsout.start_array();
        jsout.write( elem.type.str() );
        jsout.write( elem.count );
        jsout.write( elem.pos.x() );
        jsout.write( elem.pos.y() );
        jsout.write( elem.faction_id );
        jsout.write( elem.mission_id );
        jsout.write( elem.friendly );
        jsout.write( elem.name );
        jsout.end_array();
    }
    jsout.end_array();

    jsout.member( "vehicles" );
    jsout.start_array();
    for( const auto &elem : sm.vehicles ) {
        jsout.write( *elem );
    }
    jsout.end_array();

    jsout.member( "partial_constructions" );
    jsout.start_array();
    for( const auto &elem : sm.partial_constructions ) {
        jsout.write( elem.first.x() );
        jsout.write( elem.first.y() );
        jsout.write( elem.first.z() );
        jsout.write( elem.second.counter );
        jsout.write( elem.second.id.id() );
        jsout.start_array();
        for( const item &it : elem.second.components ) {
            jsout.write( it );
        }
        jsout.end_array();
        jsout.start_object();
        jsout.member( "uid", elem.second.uid );
        jsout.end_object();
    }
    jsout.end_array();

    if( !computers.empty() ) {
        jsout.member( "computers" );
        jsout.start_array();
        for( const auto &elem : computers ) {
            jsout.write( elem.first );
            jsout.write( elem.second );
        }
        jsout.end_array();
    }
    if( sm.camp ) {
        jsout.member( "camp", *sm.camp );
    }
}

void load_legacy_rubpow_submap_terrain( JsonArray &terrain_json, maptile_soa &m )
{
    item rock = item( itype_rock, calendar::turn_zero );
    item chunk = item( itype_steel_chunk, calendar::turn_zero );
    for( int j = 0; j < SEEY; j++ ) {
        for( int i = 0; i < SEEX; i++ ) {
            const ter_str_id tid( terrain_json.next_string_view() );
            if( tid == ter_t_rubble ) {
                m.ter[i][j] = ter_t_dirt;
                m.frn[i][j] = furn_id( "f_rubble" );
                m.itm[i][j].insert( rock );
                m.itm[i][j].insert( rock );
            } else if( tid == ter_t_wreckage ) {
                m.ter[i][j] = ter_t_dirt;
                m.frn[i][j] = furn_id( "f_wreckage" );
                m.itm[i][j].insert( chunk );
                m.itm[i][j].insert( chunk );
            } else if( tid == ter_t_ash ) {
                m.ter[i][j] = ter_t_dirt;
                m.frn[i][j] = furn_id( "f_ash" );
            } else if( tid == ter_t_pwr_sb_support_l ) {
                m.ter[i][j] = ter_t_support_l;
            } else if( tid == ter_t_pwr_sb_switchgear_l ) {
                m.ter[i][j] = ter_t_switchgear_l;
            } else if( tid == ter_t_pwr_sb_switchgear_s ) {
                m.ter[i][j] = ter_t_switchgear_s;
            } else {
                m.ter[i][j] = tid.id();
            }
        }
    }
}

void load_submap_terrain( const JsonValue &jv, bool rubpow_update, maptile_soa &m )
{
    JsonArray terrain_json = jv;
    if( rubpow_update ) {
        load_legacy_rubpow_submap_terrain( terrain_json, m );
        return;
    }

    const auto &migrations = ccb::internal::savegame_split::ter_migrations();
    const bool has_migrations = !migrations.empty();
    struct ter_cache_slot {
        std::string_view key;
        int_id<ter_t> ter;
        int_id<furn_t> furn;
        bool occupied = false;
    };
    std::array<ter_cache_slot, 16> ter_cache{};
    const auto hash_sv = []( std::string_view sv ) noexcept -> std::size_t {
        std::size_t h = 2166136261U;
        for( const unsigned char ch : sv ) {
            h = ( h ^ ch ) * 16777619U;
        }
        return h & 15U;
    };
    int remaining = 0;
    int_id<ter_t> iid_ter;
    int_id<furn_t> iid_furn;
    auto resolve_ter_sv = [&]( std::string_view ter_sv ) {
        ter_cache_slot &slot = ter_cache[hash_sv( ter_sv )];
        if( slot.occupied && slot.key == ter_sv ) {
            iid_ter = slot.ter;
            iid_furn = slot.furn;
            return;
        }
        ter_str_id terstr( ter_sv );
        if( has_migrations ) {
            if( const auto it = migrations.find( terstr ); it != migrations.end() ) {
                terstr = it->second.first;
                iid_furn = it->second.second.id();
            } else {
                iid_furn = furn_str_id::NULL_ID().id();
            }
        } else {
            iid_furn = furn_str_id::NULL_ID().id();
        }
        if( terstr.is_valid() ) {
            iid_ter = terstr.id();
            slot.key = ter_sv;
            slot.ter = iid_ter;
            slot.furn = iid_furn;
            slot.occupied = true;
        } else {
            debugmsg( "invalid ter_str_id '%s'", terstr.c_str() );
            iid_ter = ter_t_dirt;
        }
    };
    for( int j = 0; j < SEEY; j++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( int i = 0; i < SEEX; i++ ) {
            if( !remaining ) {
                std::string_view fast_ter_sv;
                int fast_count = 0;
                if( terrain_json.next_terrain_rle( fast_ter_sv, fast_count ) ) {
                    resolve_ter_sv( fast_ter_sv );
                    remaining = fast_count - 1;
                    if( i == 0 && j == 0 && fast_count == SEEX * SEEY && !iid_furn ) {
                        m.ter.fill( iid_ter );
                        remaining = 0;
                        j = SEEY;
                        break;
                    }
                } else {
                    JsonValue terrain_entry = terrain_json.next_value();
                    if( terrain_entry.test_string() ) {
                        resolve_ter_sv( terrain_entry.get_string_view() );
                    } else if( terrain_entry.test_array() ) {
                        JsonArray terrain_rle = terrain_entry;
                        resolve_ter_sv( terrain_rle.next_string_view() );
                        remaining = terrain_rle.next_int() - 1;
                        if( terrain_rle.size() > 2 ) {
                            terrain_rle.throw_error( "Too many values for terrain RLE" );
                        }
                    } else {
                        debugmsg( "Mapbuffer terrain data is corrupt, expected string or array." );
                    }
                }
            } else {
                --remaining;
            }
            m.ter[i][j] = iid_ter;
            if( iid_furn ) {
                m.frn[i][j] = iid_furn;
            }
        }
    }
    if( remaining ) {
        debugmsg( "Mapbuffer terrain data is corrupt, tile data remaining." );
    }
}

void load_submap_surface_layers(
    const JsonValue &jv, std::string_view member_name, submap &sm, maptile_soa &m,
    std::map<point_sm_ms, terrain_growth_state> &terrain_growth,
    std::map<point_sm_ms, int> &finite_liquids )
{
    if( member_name == "radiation" ) {
        int rad_cell = 0;
        JsonArray radiation_rle = jv;
        while( radiation_rle.has_more() ) {
            int rad_strength = radiation_rle.next_int();
            int rad_num = radiation_rle.next_int();
            for( int i = 0; i < rad_num; ++i ) {
                if( rad_cell < SEEX * SEEY ) {
                    sm.set_radiation( { rad_cell % SEEX, rad_cell / SEEX }, rad_strength );
                    rad_cell++;
                }
            }
        }
    } else if( member_name == "terrain_growth" ) {
        JsonArray growth_json = jv;
        while( growth_json.has_more() ) {
            JsonArray entry = growth_json.next_array();
            const int growth_x = entry.next_int();
            const point_sm_ms p( growth_x, entry.next_int() );
            terrain_growth_state state;
            state.fertilized_at = time_point( entry.next_int() );
            terrain_growth[p] = state;
        }
    } else if( member_name == "finite_liquids" ) {
        JsonArray liquids_json = jv;
        while( liquids_json.has_more() ) {
            JsonArray entry = liquids_json.next_array();
            const int liquid_x = entry.next_int();
            const point_sm_ms p( liquid_x, entry.next_int() );
            const int charges = entry.next_int();
            if( charges > 0 ) {
                finite_liquids[p] = charges;
            }
        }
    } else if( member_name == "furniture" ) {
        const auto &migrations = ccb::internal::savegame_split::furn_migrations();
        const bool has_migrations = !migrations.empty();
        int_id<furn_t> iid_furn;
        JsonArray furniture_json = jv;
        while( furniture_json.has_more() ) {
            int i = 0;
            int j = 0;
            std::string_view furn_sv;
            if( !furniture_json.next_xy_string( i, j, furn_sv ) ) {
                JsonArray furniture_entry = furniture_json.next_array();
                i = furniture_entry.next_int();
                j = furniture_entry.next_int();
                furn_sv = furniture_entry.next_string_view();
                if( furniture_entry.size() > 3 ) {
                    furniture_entry.throw_error( "Too many values for furniture entry." );
                }
            }
            furn_str_id furnstr( furn_sv );
            if( has_migrations ) {
                if( const auto it = migrations.find( furnstr ); it != migrations.end() ) {
                    furnstr = it->second.second;
                    if( it->second.first != ter_str_id::NULL_ID() ) {
                        m.ter[i][j] = it->second.first.id();
                    }
                }
            }
            if( furnstr.is_valid() ) {
                iid_furn = furnstr.id();
            } else {
                debugmsg( "invalid furn_str_id '%s'", furnstr.c_str() );
                iid_furn = furn_str_id::NULL_ID().id();
            }
            m.frn[i][j] = iid_furn;
        }
    }
}

void load_submap_items( const JsonValue &jv, submap &sm, maptile_soa &m )
{
    JsonArray items_json = jv;
    while( items_json.has_more() ) {
        int i = items_json.next_int();
        int j = items_json.next_int();
        const point_sm_ms p( i, j );

        if( !items_json.next_value().read( m.itm[p.x()][p.y()], false ) ) {
            debugmsg( "Items array is corrupt in submap at: %s, skipping", p.to_string() );
        }
        const ter_t &terrain = m.ter[p.x()][p.y()].obj();
        if( terrain.liquid_source_count != std::make_pair( 0, 0 ) &&
            !terrain.dries_to.is_empty() && !terrain.dries_to.is_null() ) {
            // Older finite-water saves stored the terrain's water as an
            // ordinary ground item.  Absorb it into hidden map state while
            // loading so it no longer draws an item sprite on the surface.
            int legacy_charges = 0;
            for( auto it = m.itm[p.x()][p.y()].begin(); it != m.itm[p.x()][p.y()].end(); ) {
                if( it->typeId() == terrain.liquid_source_item_id ) {
                    legacy_charges += std::max( 0, it->charges );
                    it = m.itm[p.x()][p.y()].erase( it );
                } else {
                    ++it;
                }
            }
            if( !sm.has_finite_liquid( p ) ) {
                const int stored = legacy_charges > 0 ? legacy_charges :
                                   terrain.liquid_source_count.second;
                sm.set_finite_liquid( p, std::min( stored, terrain.liquid_source_count.second ) );
            }
        }
        // Merge stackable items that older saves stored as separate entries.
        auto &items_here = m.itm[p.x()][p.y()];
        for( auto outer = items_here.begin(); outer != items_here.end(); ++outer ) {
            if( !ccb::domains::items::is_stackable( *( outer ) ) ) {
                continue;
            }
            auto inner = outer;
            ++inner;
            while( inner != items_here.end() ) {
                if( ccb::domains::items::merge_charges( *( outer ), *inner ) ) {
                    inner = items_here.erase( inner );
                } else {
                    ++inner;
                }
            }
        }
        for( item &it : m.itm[p.x()][p.y()] ) {
            ccb::domains::items::bind_item_world( it, jv.world() );
            if( it.is_emissive() ) {
                sm.update_lum_add( p, it );
            }
            sm.active_items.add( it, p );
        }
    }
}

void load_submap_fields( const JsonValue &jv, int version, submap &sm, maptile_soa &m )
{
    JsonArray fields_json = jv;
    while( fields_json.has_more() ) {
        int i = fields_json.next_int();
        int j = fields_json.next_int();
        JsonArray field_json = fields_json.next_array();
        while( field_json.has_more() ) {
            JsonValue type_value = field_json.next_value();
            if( !type_value.test_string() ) {
                continue;
            }
            field_type_str_id ft = field_type_str_id( type_value.get_string_view() );
            const int intensity = field_json.next_int();
            const int age = field_json.next_int();
            effect_source source;
            if( version >= 39 ) {
                const JsonObject source_obj = field_json.next_object();
                source.deserialize( source_obj );
            }
            if( auto it = ccb::internal::savegame_split::field_migrations().find( ft );
                it != ccb::internal::savegame_split::field_migrations().end() ) {
                ft = it->second;
            }
            if( !ft.is_valid() ) {
                debugmsg( "invalid field_type_str_id '%s'", ft.c_str() );
            } else if( ft != field_type_str_id::NULL_ID() &&
                       m.fld[i][j].add_field( ft.id(), intensity, time_duration::from_turns( age ), source ) ) {
                sm.field_count++;
            }
        }
    }
}

void load_submap_traps_and_fields(
    const JsonValue &jv, std::string_view member_name, int version, submap &sm, maptile_soa &m )
{
    if( member_name == "traps" ) {
        JsonArray traps_json = jv;
        for( JsonArray trap_entry : traps_json ) {
            int i = trap_entry.next_int();
            int j = trap_entry.next_int();
            const point_sm_ms p( i, j );
            const trap_str_id trid( trap_entry.next_string_view() );
            m.trp[p.x()][p.y()] = trid.id();
            if( trap_entry.has_more() ) {
                std::optional<std::string> trap_item_type = std::nullopt;
                trap_entry.read_next( trap_item_type );
                if( trap_item_type.has_value() ) {
                    const_cast<trap &>( m.trp[p.x()][p.y()].obj() ).set_trap_data( itype_id(
                                trap_item_type.value() ) );
                }
            }
            if( trap_entry.size() > 4 ) {
                trap_entry.throw_error( "Too many values for trap entry" );
            }
        }
    } else if( member_name == "fields" ) {
        load_submap_fields( jv, version, sm, m );
    }
}

void load_submap_cosmetics_and_spawns(
    const JsonValue &jv, std::string_view member_name, submap &sm,
    std::map<point_sm_ms, ter_id> &original_terrain )
{
    if( member_name == "graffiti" ) {
        JsonArray graffiti_json = jv;
        for( JsonArray graffiti_entry : graffiti_json ) {
            int i = graffiti_entry.next_int();
            int j = graffiti_entry.next_int();
            sm.set_graffiti( point_sm_ms( i, j ), graffiti_entry.next_string() );
            if( graffiti_entry.size() > 3 ) {
                graffiti_entry.throw_error( "Too many values for graffiti" );
            }
        }
    } else if( member_name == "cosmetics" ) {
        JsonArray cosmetics_json = jv;
        std::map<std::string, std::string> tcosmetics;
        for( JsonArray cosmetic_entry : cosmetics_json ) {
            int i = cosmetic_entry.next_int();
            int j = cosmetic_entry.next_int();
            const point_sm_ms p( i, j );
            JsonValue cosmetic_value = cosmetic_entry.next_value();
            if( cosmetic_value.test_string() ) {
                std::string type = cosmetic_value.get_string();
                std::string str = cosmetic_entry.next_string();
                sm.insert_cosmetic( p, type, str );
            } else {
                cosmetic_value.read( tcosmetics );
                for( auto &cosm : tcosmetics ) {
                    sm.insert_cosmetic( p, cosm.first, cosm.second );
                }
                tcosmetics.clear();
            }
            if( cosmetic_entry.has_more() ) {
                cosmetic_entry.throw_error( "Too many values for cosmetics" );
            }
        }
    } else if( member_name == "phase_reverts" ) {
        JsonArray pr_json = jv;
        while( pr_json.has_more() ) {
            JsonArray entry = pr_json.next_array();
            int i = entry.next_int();
            int j = entry.next_int();
            const point_sm_ms p( i, j );
            ter_str_id tstr = ter_str_id( entry.next_string_view() );
            if( tstr.is_valid() ) {
                original_terrain.emplace( p, tstr.id() );
            }
        }
    } else if( member_name == "spawns" ) {
        JsonArray spawns_json = jv;
        for( JsonArray spawn_entry : spawns_json ) {
            const mtype_id type = mtype_id( spawn_entry.next_string_view() );
            int count = spawn_entry.next_int();
            int i = spawn_entry.next_int();
            int j = spawn_entry.next_int();
            const point_sm_ms p( i, j );
            int faction_id = spawn_entry.next_int();
            int mission_id = spawn_entry.next_int();
            bool friendly = spawn_entry.next_bool();
            std::optional<std::string> name = std::nullopt;
            spawn_entry.read_next( name );
            if( spawn_entry.has_more() ) {
                spawn_entry.throw_error( "Too many values for spawn" );
            }
            sm.spawns.emplace_back( type, count, p, faction_id, mission_id, friendly, name );
        }
    }
}

void load_submap_structures(
    const JsonValue &jv, std::string_view member_name, submap &sm,
    std::map<point_sm_ms, computer> &computers )
{
    if( member_name == "vehicles" ) {
        JsonArray vehicles_json = jv;
        for( JsonValue vehicle_json : vehicles_json ) {
            try {
                std::unique_ptr<vehicle> veh = std::make_unique<vehicle>( vproto_id() );
                veh->bind_world( jv.world() );
                veh->deserialize( vehicle_json );
                sm.vehicles.emplace_back( std::move( veh ) );
            } catch( const JsonError &err ) {
                debugmsg( err.what() );
            }
        }
    } else if( member_name == "partial_constructions" ) {
        JsonArray partial_constructions_json = jv;
        while( partial_constructions_json.has_more() ) {
            partial_con pc;
            int i = partial_constructions_json.next_int();
            int j = partial_constructions_json.next_int();
            int k = partial_constructions_json.next_int();
            tripoint_sm_ms pt( i, j, k );
            pc.counter = partial_constructions_json.next_int();
            JsonValue construction_id_value = partial_constructions_json.next_value();
            if( construction_id_value.test_int() ) {
                pc.id = construction_id( construction_id_value.get_int() );
            } else {
                pc.id = construction_str_id( construction_id_value.get_string_view() ).id();
            }
            JsonArray components_json = partial_constructions_json.next_array();
            for( JsonObject component_json : components_json ) {
                item tmp;
                tmp.deserialize( component_json );
                pc.components.push_back( tmp );
            }
            if( partial_constructions_json.has_more() && partial_constructions_json.test_object() ) {
                partial_constructions_json.next_object().read( "uid", pc.uid );
            }
            if( ccb::sim::WorldRuntime *const world = jv.world() ) {
                if( pc.uid <= 0 ) {
                    pc.uid = ccb::domains::game::assign_construction_uid( *world );
                } else {
                    ccb::domains::game::observe_construction_uid( *world, pc.uid );
                }
            } else if( pc.uid <= 0 ) {
                int64_t next_uid = 1;
                for( const auto &entry : sm.partial_constructions ) {
                    next_uid = std::max( next_uid, entry.second.uid + 1 );
                }
                pc.uid = next_uid;
            }
            sm.partial_constructions[pt] = pc;
        }
    } else if( member_name == "computers" ) {
        if( jv.test_array() ) {
            JsonArray computers_json = jv;
            while( computers_json.has_more() ) {
                point_sm_ms loc;
                computers_json.next_value().read( loc );
                auto new_comp_it = computers.emplace( loc, computer( "BUGGED_COMPUTER", -100,
                                                      tripoint_abs_ms::invalid ) ).first;
                computers_json.next_value().read( new_comp_it->second );
            }
        }
    } else if( member_name == "camp" ) {
        sm.camp = std::make_unique<basecamp>();
        sm.camp->bind_world( jv.world() );
        sm.camp->deserialize( jv );
    }
}

} // namespace

void submap::store( JsonOut &jsout ) const
{
    jsout.member( "turn_last_touched", last_touched );
    jsout.member( "temperature", temperature_mod );

    // Terrain is saved using a simple RLE scheme.  Legacy saves don't have
    // this feature but the algorithm is backward compatible.
    jsout.member( "terrain" );
    jsout.start_array();
    if( is_uniform() ) {
        ccb::internal::savegame_split::store_submap_uniform_terrain( jsout, uniform_ter );
        jsout.end_array();
        return;
    }
    ccb::internal::savegame_split::store_submap_terrain_and_rad(
        jsout, *m, terrain_growth, finite_liquids );
    store_surface_grades( jsout );
    ccb::internal::savegame_split::store_submap_tile_contents( jsout, *this, *m );
    store_submap_metadata( jsout, *this, original_terrain, computers );
}

void submap::load( const JsonValue &jv, std::string_view member_name, int version )
{
    mark_dirty();
    invalidate_actualize_feature_mask();
    if( member_name == "terrain" || member_name == "furniture" ) {
        geometry_version_.changed();
    }
    ensure_nonuniform();
    if( member_name == "turn_last_touched" ) {
        last_touched = time_point( jv.get_int() );
    } else if( member_name == "temperature" ) {
        temperature_mod = jv.get_int();
    } else if( member_name == "terrain" ) {
        load_submap_terrain( jv, version < 22, *m );
    } else if( member_name == "radiation" || member_name == "terrain_growth" ||
               member_name == "finite_liquids" || member_name == "furniture" ) {
        load_submap_surface_layers( jv, member_name, *this, *m, terrain_growth, finite_liquids );
    } else if( member_name == "items" ) {
        load_submap_items( jv, *this, *m );
    } else if( member_name == "traps" || member_name == "fields" ) {
        load_submap_traps_and_fields( jv, member_name, version, *this, *m );
    } else if( member_name == "graffiti" || member_name == "cosmetics" ||
               member_name == "phase_reverts" || member_name == "spawns" ) {
        load_submap_cosmetics_and_spawns( jv, member_name, *this, original_terrain );
    } else if( member_name == "surface_grades" ) {
        load_surface_grades( jv );
    } else {
        load_submap_structures( jv, member_name, *this, computers );
    }
}
