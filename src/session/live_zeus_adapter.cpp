#include "session/live_zeus_adapter.h"

#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/game/init.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/game/world_ops.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "session/live_world_adapter.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

namespace ccb::internal::live_zeus_split
{
struct adapter_state {
    ccb::session::live_zeus_adapter adapter;
};
} // namespace ccb::internal::live_zeus_split

namespace ccb::session
{
namespace
{

using protocol::actor_handle;
using protocol::entity_kind;
using protocol::entity_ref;
using protocol::property_value;
using protocol::world_coord;
using protocol::world_target;

world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return { p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const world_coord &p ) noexcept
{
    return tripoint_abs_ms( p.x, p.y, p.z );
}

entity_ref make_handle( const entity_kind kind, const std::int64_t id ) noexcept
{
    return id > 0 ? entity_ref::from_raw( kind, static_cast<std::uint64_t>( id ) ) : entity_ref{};
}

std::string read_furn_str( const map &here, const tripoint_bub_ms &bub )
{
    return here.has_furn( bub ) ? here.furn( bub ).id().str() : std::string( "f_null" );
}

bool fail_b( std::string &err, const std::string &msg )
{
    err = msg;
    return false;
}

core::status fail_st( const core::status_code c, std::string msg )
{
    return core::status::failure( c, std::move( msg ) );
}

bool resolve_tile( sim::WorldRuntime *world, const world_coord &pos, map *&out_map,
                   tripoint_bub_ms &out_bub, std::string &err )
{
    if( world == nullptr ) {
        return fail_b( err, "Game instance unavailable" );
    }
    map &here = world->current_map();
    out_bub = here.get_bub( to_abs( pos ) );
    if( !here.inbounds( out_bub ) ) {
        return fail_b( err, "Target coordinates out of map bounds" );
    }
    out_map = &here;
    return true;
}

Character *resolve_character( sim::WorldRuntime *world, const std::int64_t raw_id,
                              shared_ptr_fast<npc> &keep_npc, std::string &err )
{
    if( world == nullptr || raw_id < 0 || raw_id > std::numeric_limits<int>::max() ) {
        err = world != nullptr ? "Invalid character handle" : "Game instance unavailable";
        return nullptr;
    }
    const character_id cid( static_cast<int>( raw_id ) );
    if( !cid.is_valid() ) {
        err = "Invalid character id";
        return nullptr;
    }
    Character &you = world->u();
    if( you.getID() == cid ) {
        return !you.is_dead_state() ? &you : ( err = "Avatar is dead", nullptr );
    }
    keep_npc = world->overmaps()->find_npc( cid );
    return ( keep_npc && !keep_npc->is_dead_state() )
           ? keep_npc.get() : ( err = "Character not found", nullptr );
}

monster *resolve_monster( sim::WorldRuntime *world, const std::uint64_t raw_id,
                          shared_ptr_fast<monster> &keep_mon, std::string &err )
{
    if( world == nullptr || raw_id == 0 ||
        raw_id > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
        err = world != nullptr ? "Invalid monster handle" : "Game instance unavailable";
        return nullptr;
    }
    keep_mon = ( *world->creatures() ).find_by_uid( static_cast<std::int64_t>( raw_id ) );
    return ( keep_mon && !keep_mon->is_dead() )
           ? keep_mon.get() : ( err = "Monster not found", nullptr );
}

struct resolved_creature {
    Creature *creature = nullptr;
    Character *character = nullptr;
    monster *mon = nullptr;
    shared_ptr_fast<npc> keep_npc;
    shared_ptr_fast<monster> keep_mon;
    entity_ref handle;
};

bool resolve_target_creature( sim::WorldRuntime *world, const world_target &target,
                              resolved_creature &out, std::string &err )
{
    if( world == nullptr ) {
        return fail_b( err, "Game instance unavailable" );
    }
    if( const auto *actor = std::get_if<actor_handle>( &target ) ) {
        out.creature = out.character = resolve_character( world, actor->value, out.keep_npc, err );
        out.handle = make_handle( entity_kind::character, actor->value );
        return out.creature != nullptr;
    }
    if( const auto *ent = std::get_if<entity_ref>( &target ) ) {
        out.handle = *ent;
        if( ent->kind() == entity_kind::monster ) {
            out.creature = out.mon = resolve_monster( world, ent->raw_id(), out.keep_mon, err );
            return out.creature != nullptr;
        }
        if( ent->kind() == entity_kind::character ) {
            const std::optional<int> cid = ent->as_character_id();
            if( !cid.has_value() ) {
                return fail_b( err, "Invalid character entity handle" );
            }
            out.creature = out.character = resolve_character(
                                               world, static_cast<std::int64_t>( *cid ), out.keep_npc, err );
            return out.creature != nullptr;
        }
        return fail_b( err, "Unsupported entity_kind for creature lookup" );
    }
    const auto *coord = std::get_if<world_coord>( &target );
    map *here = nullptr;
    tripoint_bub_ms bub;
    if( !coord || !resolve_tile( world, *coord, here, bub, err ) ) {
        return coord ? false : fail_b( err, "Invalid or empty world_target" );
    }
    Creature *c = ( *world->creatures() ).creature_at( bub, true );
    if( !c || c->is_dead_state() ) {
        return fail_b( err, "No living creature at target coordinates" );
    }
    if( const std::optional<std::uint64_t> mon_uid = c->ensure_monster_uid() ) {
        out.creature = out.mon = resolve_monster( world, *mon_uid, out.keep_mon, err );
        out.handle = make_handle( entity_kind::monster, static_cast<std::int64_t>( *mon_uid ) );
        return out.creature != nullptr;
    }
    const std::optional<int> char_id = c->character_stable_id();
    if( !char_id ) {
        return fail_b( err, "Character has invalid id" );
    }
    out.creature = out.character = resolve_character(
                                       world, static_cast<std::int64_t>( *char_id ), out.keep_npc, err );
    out.handle = make_handle( entity_kind::character, *char_id );
    return out.creature != nullptr;
}

template<typename Fn>
void for_each_nearby_npc( sim::WorldRuntime *world, const tripoint_abs_ms &center_abs,
                          const int sm_radius, Fn &&fn )
{
    for( npc &cand : ( *world->creatures() ).all_npcs() ) {
        fn( cand );
    }
    for( const shared_ptr_fast<npc> &cand :
         world->overmaps()->get_npcs_near( project_to<coords::sm>( center_abs ), sm_radius ) ) {
        if( cand ) {
            fn( *cand );
        }
    }
}

std::unordered_set<int> collect_npc_ids( sim::WorldRuntime *world,
        const tripoint_abs_ms &center_abs )
{
    std::unordered_set<int> ids;
    for_each_nearby_npc( world, center_abs, 4, [&]( const npc & ex ) {
        if( ex.getID().is_valid() ) {
            ids.insert( ex.getID().get_value() );
        }
    } );
    return ids;
}

npc *find_new_npc( sim::WorldRuntime *world, const tripoint_bub_ms &spawn_pt,
                   const tripoint_abs_ms &center_abs, const std::unordered_set<int> &existing_ids )
{
    auto is_new = [&]( const npc & c ) {
        return c.getID().is_valid() && !c.is_dead() && existing_ids.count( c.getID().get_value() ) == 0;
    };
    if( npc *at_tile = ( *world->creatures() ).creature_at<npc>( spawn_pt, true );
        at_tile && is_new( *at_tile ) ) {
        return at_tile;
    }
    npc *found = nullptr;
    for_each_nearby_npc( world, center_abs, 4, [&]( npc & cand ) {
        if( !found && is_new( cand ) ) {
            found = &cand;
        }
    } );
    return found;
}

core::status delete_npc_by_id( sim::WorldRuntime *world, const character_id cid,
                               sim::creatures::ai_order_registry &orders )
{
    if( world == nullptr ) {
        return fail_st( core::status_code::precondition_failed, "Game instance unavailable" );
    }
    if( !cid.is_valid() ) {
        return fail_st( core::status_code::invalid_argument, "Invalid character id" );
    }
    if( world->u().getID() == cid ) {
        return fail_st( core::status_code::invalid_argument, "Cannot delete the player avatar" );
    }
    overmapbuffer &omb = *world->overmaps();
    if( !omb.find_npc( cid ) ) {
        return fail_st( core::status_code::not_found, "NPC not found" );
    }
    world->sim_ops()->remove_npc_follower( cid.get_value() );
    world->sim_ops()->remove_npc( cid.get_value() );
    omb.remove_npc( cid );
    orders.clear_order( make_handle( entity_kind::character, cid.get_value() ) );
    return core::status::success();
}

} // namespace

bool live_zeus_adapter::inspect_target( const world_target &target,
                                        protocol::inspect_snapshot &out_snapshot,
                                        std::string &out_error ) const
{
    out_snapshot = protocol::inspect_snapshot{};
    sim::WorldRuntime *const world = runtime_;
    if( world == nullptr ) {
        return fail_b( out_error, "Game instance unavailable" );
    }
    if( const auto *coord = std::get_if<world_coord>( &target ) ) {
        map *here = nullptr;
        tripoint_bub_ms bub;
        if( !resolve_tile( world, *coord, here, bub, out_error ) ) {
            return false;
        }
        const std::string ter_id_str = here->ter( bub ).id().str();
        out_snapshot.target = target;
        out_snapshot.type_id = ter_id_str;
        out_snapshot.display_name = here->tername( bub );
        out_snapshot.fields = {
            { "terrain_id", "Terrain ID", "tile", ter_id_str, false },
            { "furniture_id", "Furniture ID", "tile", read_furn_str( *here, bub ), false },
            { "field_count", "Field Count", "tile", static_cast<std::int64_t>( here->field_at( bub ).field_count() ), true },
            { "light_level", "Light Level", "tile", static_cast<std::int64_t>( here->light_at( bub ) ), true },
            { "seen", "Seen", "tile", here->pl_sees( bub, -1 ), true }
        };
        return true;
    }

    resolved_creature rc;
    if( !resolve_target_creature( world, target, rc, out_error ) ) {
        return false;
    }
    out_snapshot.target = target;
    if( rc.mon ) {
        out_snapshot.type_id = rc.mon->type->id.str();
        out_snapshot.display_name = rc.mon->disp_name();
        out_snapshot.fields = {
            { "type_id", "Type ID", "identity", out_snapshot.type_id, true },
            { "name", "Name", "identity", out_snapshot.display_name, true },
            { "pos", "Position", "transform", to_wc( rc.mon->pos_abs() ), false },
            { "hp", "HP", "stats", static_cast<std::int64_t>( rc.mon->get_hp() ), false },
            { "hp_max", "Max HP", "stats", static_cast<std::int64_t>( rc.mon->get_hp_max() ), true },
            { "speed", "Speed", "stats", static_cast<std::int64_t>( rc.mon->get_speed() ), true },
            { "anger", "Anger", "ai", static_cast<std::int64_t>( rc.mon->anger ), false },
            { "morale", "Morale", "ai", static_cast<std::int64_t>( rc.mon->morale ), false },
            { "faction", "Faction", "ai", rc.mon->faction.id().str(), true }
        };
        return true;
    }

    const bool controlled = rc.character->has_native_player_control() ||
                            ( rc.character->world() != nullptr &&
                              rc.character->world()->controls() != nullptr &&
                              rc.character->world()->controls()->controlled( *rc.character ) );
    out_snapshot.type_id = controlled ? "avatar" : "npc";
    out_snapshot.display_name = rc.character->disp_name();
    out_snapshot.fields = {
        { "name", "Name", "identity", rc.character->identity().name, true },
        { "pos", "Position", "transform", to_wc( rc.character->pos_abs() ), false },
        { "hp", "HP", "stats", static_cast<std::int64_t>( rc.character->get_hp() ), true },
        { "moves", "Moves", "stats", static_cast<std::int64_t>( rc.character->get_moves() ), false }
    };
    if( const std::string faction_str = rc.character->get_zeus_faction_id(); !faction_str.empty() ) {
        out_snapshot.fields.push_back( { "faction", "Faction", "ai", faction_str, true } );
        out_snapshot.fields.push_back( { "attitude", "Attitude", "ai", npc_attitude_id( rc.character->get_attitude() ), true } );
    }
    return true;
}

bool live_zeus_adapter::apply_patch( const world_target &target,
                                     const protocol::property_patch &patch,
                                     property_value &out_previous_value,
                                     std::string &out_error )
{
    sim::WorldRuntime *const world = runtime_;
    if( !world ) {
        return fail_b( out_error, "Game instance unavailable" );
    }
    if( const auto *coord = std::get_if<world_coord>( &target ) ) {
        const auto *sv = std::get_if<std::string>( &patch.value );
        std::string cur_ter;
        std::string cur_furn;
        if( !read_tile( *coord, cur_ter, cur_furn ) ) {
            return fail_b( out_error, "Target coordinates out of map bounds or game unavailable" );
        }
        if( patch.key != "terrain_id" && patch.key != "furniture_id" ) {
            return fail_b( out_error, "Unsupported or read-only tile property: " + patch.key );
        }
        if( !sv || sv->empty() ) {
            return fail_b( out_error, "Tile property requires non-empty string value" );
        }
        out_previous_value = ( patch.key == "terrain_id" ) ? cur_ter : cur_furn;
        const core::status st = write_tile( *coord, patch.key == "terrain_id" ? *sv : std::string(),
                                            patch.key == "furniture_id" ? *sv : std::string() );
        return st.ok() ? true : fail_b( out_error, st.message );
    }
    if( patch.key == "pos" ) {
        const auto *dest = std::get_if<world_coord>( &patch.value );
        world_coord prev_pos;
        if( !dest ) {
            return fail_b( out_error, "Property 'pos' requires world_coord value" );
        }
        const core::status st = teleport_entity( target, *dest, prev_pos );
        return st.ok() ? ( out_previous_value = prev_pos, true ) : fail_b( out_error, st.message );
    }
    resolved_creature rc;
    if( !resolve_target_creature( world, target, rc, out_error ) ) {
        return false;
    }
    const auto *iv = std::get_if<std::int64_t>( &patch.value );
    if( !iv ) {
        return fail_b( out_error, "Property requires integer value: " + patch.key );
    }
    auto apply_clamped = [&]( int &field, const int lo, const int hi ) {
        out_previous_value = static_cast<std::int64_t>( field );
        field = static_cast<int>( std::clamp<std::int64_t>( *iv, lo, hi ) );
        return true;
    };
    if( rc.mon ) {
        if( patch.key == "hp" ) {
            if( *iv < 1 || *iv > std::numeric_limits<int>::max() ) {
                return fail_b( out_error, "Monster hp must be >= 1" );
            }
            out_previous_value = static_cast<std::int64_t>( rc.mon->get_hp() );
            rc.mon->set_hp( static_cast<int>( *iv ) );
            return true;
        }
        if( patch.key == "anger" ) {
            return apply_clamped( rc.mon->anger, -1000, 1000 );
        }
        if( patch.key == "morale" ) {
            return apply_clamped( rc.mon->morale, -1000, 1000 );
        }
        return fail_b( out_error, "Unsupported or read-only monster property: " + patch.key );
    }
    if( patch.key == "moves" ) {
        out_previous_value = static_cast<std::int64_t>( rc.character->get_moves() );
        rc.character->set_moves( static_cast<int>( std::clamp<std::int64_t>( *iv, -100000, 100000 ) ) );
        return true;
    }
    return fail_b( out_error, "Unsupported or read-only character property: " + patch.key );
}

sim::zeus_spawn_result live_zeus_adapter::spawn_entity( const protocol::spawn_entity_cmd &cmd )
{
    sim::zeus_spawn_result res;
    sim::WorldRuntime *const world = runtime_;
    map *here = nullptr;
    tripoint_bub_ms center;
    if( !resolve_tile( world, cmd.position, here, center, res.error ) ) {
        return res;
    }
    if( cmd.type_id.empty() || cmd.count <= 0 ) {
        res.error = cmd.type_id.empty() ? "spawn_entity requires non-empty type_id"
                    : "spawn_entity count must be positive";
        return res;
    }
    const int count = std::min( cmd.count, 64 );
    const int radius = std::clamp( cmd.radius, 0, 20 );

    if( cmd.kind == entity_kind::monster ) {
        const mtype_id mid( cmd.type_id );
        if( !mid.is_valid() ||
            ( !cmd.faction_id.empty() && !mfaction_str_id( cmd.faction_id ).is_valid() ) ) {
            res.error = mid.is_valid() ? "Invalid monster faction_id: " + cmd.faction_id
                        : "Invalid monster type_id: " + cmd.type_id;
            return res;
        }
        for( int i = 0; i < count; ++i ) {
            monster *placed = world->sim_ops() != nullptr ? world->sim_ops()->place_critter_around(
                                  mid.str(), world_coord{ center.x(), center.y(), center.z() }, radius ) : nullptr;
            if( !placed ) {
                break;
            }
            if( !cmd.faction_id.empty() ) {
                placed->faction = mfaction_str_id( cmd.faction_id ).id();
            }
            placed->ensure_uid();
            res.spawned.push_back( make_handle( entity_kind::monster, placed->uid().get_value() ) );
        }
        res.ok = !res.spawned.empty();
        res.error = res.ok ? std::string() : "Failed to place monster near target coordinates";
        return res;
    }

    if( cmd.kind == entity_kind::character ) {
        const npc_template_id tid( cmd.type_id );
        if( !tid.is_valid() ||
            ( !cmd.faction_id.empty() &&
              ( world->factions() == nullptr ||
                world->factions()->get( faction_id( cmd.faction_id ), false ) == nullptr ) ) ) {
            res.error = tid.is_valid() ? "Invalid NPC faction_id: " + cmd.faction_id
                        : "Invalid npc template type_id: " + cmd.type_id;
            return res;
        }
        for( int i = 0; i < count; ++i ) {
            tripoint_bub_ms pt = center;
            const bool direct = here->passable_ter_furn( center ) &&
                                !( *world->creatures() ).creature_at( center, true );
            if( !direct ) {
                world_coord pt_wc;
                if( radius <= 0 || world->sim_ops() == nullptr ||
                    !world->sim_ops()->find_nearby_spawn_point(
                        world_coord{ center.x(), center.y(), center.z() }, std::string_view{},
                        0, radius, pt_wc, false, false, false ) ) {
                    break;
                }
                pt = tripoint_bub_ms( pt_wc.x, pt_wc.y, pt_wc.z );
            }
            const tripoint_abs_ms abs_spawn = here->get_abs( pt );
            const std::unordered_set<int> prev_ids = collect_npc_ids( world, abs_spawn );
            std::string uid;
            std::vector<std::string> traits;
            if( world->sim_ops() == nullptr ||
                !world->sim_ops()->spawn_npc(
                    world_coord{ pt.x(), pt.y(), pt.z() }, tid.str(), uid, traits, std::nullopt ) ) {
                break;
            }
            npc *placed = find_new_npc( world, pt, abs_spawn, prev_ids );
            if( !placed || !placed->getID().is_valid() ) {
                break;
            }
            if( !cmd.faction_id.empty() ) {
                placed->set_fac( faction_id( cmd.faction_id ) );
            }
            res.spawned.push_back( make_handle( entity_kind::character, placed->getID().get_value() ) );
        }
        res.ok = !res.spawned.empty();
        res.error = res.ok ? std::string() : "Failed to spawn NPC near target coordinates";
        return res;
    }

    if( cmd.kind == entity_kind::item_stack ) {
        const itype_id iid( cmd.type_id );
        if( !iid.is_valid() || !here->can_put_items_ter_furn( center ) ) {
            res.error = iid.is_valid() ? "Cannot place items on target tile"
                        : "Invalid item type_id: " + cmd.type_id;
            return res;
        }
        for( int i = 0; i < count; ++i ) {
            here->add_item_or_charges( center, item( iid, calendar::now( here->world() ) ) );
        }
        res.ok = true;
        return res;
    }

    res.error = "Unsupported entity_kind for spawn_entity";
    return res;
}

core::status live_zeus_adapter::delete_entity( const world_target &target, const int radius )
{
    sim::WorldRuntime *const world = runtime_;
    if( !world ) {
        return fail_st( core::status_code::precondition_failed, "Game instance unavailable" );
    }
    if( const auto *actor = std::get_if<actor_handle>( &target ) ) {
        return ( !actor->is_valid() || actor->value > std::numeric_limits<int>::max() )
               ? fail_st( core::status_code::invalid_argument, "Invalid actor handle" )
               : delete_npc_by_id( world, character_id( static_cast<int>( actor->value ) ), orders_ );
    }
    if( const auto *ent = std::get_if<entity_ref>( &target ) ) {
        if( ent->kind() == entity_kind::monster ) {
            shared_ptr_fast<monster> keep_mon;
            std::string err;
            monster *mon = resolve_monster( world, ent->raw_id(), keep_mon, err );
            if( !mon ) {
                return fail_st( core::status_code::not_found, err );
            }
            ( *world->creatures() ).remove( *mon );
            orders_.clear_order( *ent );
            return core::status::success();
        }
        if( ent->kind() == entity_kind::character ) {
            const std::optional<int> cid = ent->as_character_id();
            return !cid.has_value()
                   ? fail_st( core::status_code::invalid_argument, "Invalid character handle" )
                   : delete_npc_by_id( world, character_id( *cid ), orders_ );
        }
        return fail_st( core::status_code::unsupported, "Unsupported entity_kind for delete_entity" );
    }
    const auto *coord = std::get_if<world_coord>( &target );
    if( !coord ) {
        return fail_st( core::status_code::invalid_argument, "delete_entity requires a valid target" );
    }
    map *here = nullptr;
    tripoint_bub_ms center;
    std::string err;
    if( !resolve_tile( world, *coord, here, center, err ) ) {
        return fail_st( core::status_code::invalid_argument, err );
    }
    const int r = std::clamp( radius, 0, 20 );
    std::vector<shared_ptr_fast<monster>> mons;
    for( const shared_ptr_fast<monster> &mon : ( *world->creatures() ).get_monsters_list() ) {
        if( mon && !mon->is_dead() && rl_dist( center, mon->pos_bub( *here ) ) <= r ) {
            mons.push_back( mon );
        }
    }
    for( const shared_ptr_fast<monster> &mon : mons ) {
        if( mon->uid().is_valid() ) {
            orders_.clear_order( make_handle( entity_kind::monster, mon->uid().get_value() ) );
        }
        ( *world->creatures() ).remove( *mon );
    }
    std::vector<character_id> npcs;
    const character_id avatar_id = world->u().getID();
    const tripoint_abs_sm center_sm = project_to<coords::sm>( here->get_abs( center ) );
    for( const shared_ptr_fast<npc> &guy : world->overmaps()->get_npcs_near( center_sm, 2 ) ) {
        if( guy && guy->getID().is_valid() && guy->getID() != avatar_id &&
            !guy->is_dead_state() && rl_dist( center, guy->pos_bub( *here ) ) <= r ) {
            npcs.push_back( guy->getID() );
        }
    }
    for( const character_id cid : npcs ) {
        delete_npc_by_id( world, cid, orders_ );
    }
    for( int dy = -r; dy <= r; ++dy ) {
        for( int dx = -r; dx <= r; ++dx ) {
            const tripoint_bub_ms pt = center + tripoint( dx, dy, 0 );
            if( here->inbounds( pt ) && here->has_items( pt ) ) {
                here->i_clear( pt );
            }
        }
    }
    return core::status::success();
}

core::status live_zeus_adapter::teleport_entity( const world_target &target,
        const world_coord &destination,
        world_coord &out_previous_pos )
{
    sim::WorldRuntime *const world = runtime_;
    map *here = nullptr;
    tripoint_bub_ms dest_bub;
    std::string err;
    if( !resolve_tile( world, destination, here, dest_bub, err ) ) {
        return fail_st( core::status_code::invalid_argument, err );
    }
    resolved_creature rc;
    if( !resolve_target_creature( world, target, rc, err ) ) {
        return fail_st( core::status_code::not_found, err );
    }
    const tripoint_abs_ms prev_abs = rc.creature->pos_abs();
    if( prev_abs != here->get_abs( dest_bub ) &&
        ( *world->creatures() ).creature_at( dest_bub, true ) != nullptr ) {
        return fail_st( core::status_code::precondition_failed, "Destination tile is occupied" );
    }
    out_previous_pos = to_wc( prev_abs );
    rc.creature->setpos( *here, dest_bub, false );
    return core::status::success();
}

bool live_zeus_adapter::read_tile( const world_coord &pos,
                                   std::string &out_terrain_id,
                                   std::string &out_furniture_id ) const
{
    sim::WorldRuntime *const world = runtime_;
    map *here = nullptr;
    tripoint_bub_ms bub;
    std::string ignored;
    if( !resolve_tile( world, pos, here, bub, ignored ) ) {
        return false;
    }
    out_terrain_id = here->ter( bub ).id().str();
    out_furniture_id = read_furn_str( *here, bub );
    return true;
}

core::status live_zeus_adapter::write_tile( const world_coord &pos,
        const std::string &terrain_id,
        const std::string &furniture_id )
{
    sim::WorldRuntime *const world = runtime_;
    map *here = nullptr;
    tripoint_bub_ms bub;
    std::string err;
    if( !resolve_tile( world, pos, here, bub, err ) ) {
        return fail_st( core::status_code::invalid_argument, err );
    }
    if( !terrain_id.empty() && !ter_str_id( terrain_id ).is_valid() ) {
        return fail_st( core::status_code::invalid_argument, "Invalid terrain_id: " + terrain_id );
    }
    if( !furniture_id.empty() && furniture_id != "f_null" &&
        !furn_str_id( furniture_id ).is_valid() ) {
        return fail_st( core::status_code::invalid_argument,
                        "Invalid furniture_id: " + furniture_id );
    }
    if( !terrain_id.empty() ) {
        here->ter_set( bub, ter_str_id( terrain_id ).id() );
    }
    if( !furniture_id.empty() ) {
        here->furn_set( bub,
                        furniture_id == "f_null" ? furn_str_id::NULL_ID().id()
                        : furn_str_id( furniture_id ).id() );
    }
    return core::status::success();
}

core::status live_zeus_adapter::set_ai_order( const protocol::set_ai_order_cmd &cmd )
{
    sim::WorldRuntime *const world = runtime_;
    resolved_creature rc;
    std::string err;
    if( !resolve_target_creature( world, cmd.target, rc, err ) ) {
        return fail_st( core::status_code::not_found, err );
    }
    if( rc.mon ) {
        if( !cmd.faction_id.empty() ) {
            if( cmd.faction_id == "friendly" ) {
                rc.mon->make_friendly();
            } else if( mfaction_str_id( cmd.faction_id ).is_valid() ) {
                rc.mon->faction = mfaction_str_id( cmd.faction_id ).id();
            } else {
                return fail_st( core::status_code::invalid_argument,
                                "Invalid monster faction_id: " + cmd.faction_id );
            }
        }
        const tripoint_abs_ms dest_abs = to_abs( cmd.destination );
        if( cmd.order == protocol::ai_order_kind::idle ) {
            rc.mon->unset_dest();
            rc.mon->wandf = 0;
        } else if( cmd.order == protocol::ai_order_kind::guard_area ) {
            rc.mon->unset_dest();
            rc.mon->wander_to( dest_abs, std::max( 1, cmd.radius ) );
        } else {
            rc.mon->set_dest( dest_abs );
            if( cmd.order == protocol::ai_order_kind::patrol ) {
                rc.mon->wander_to( dest_abs, std::max( 1, cmd.radius ) );
            } else if( cmd.order == protocol::ai_order_kind::attack_target ) {
                rc.mon->anger = std::max( rc.mon->anger, 100 );
            }
        }
    } else if( npc *guy = rc.character ? rc.character->as_npc() : nullptr ) {
        if( !cmd.faction_id.empty() ) {
            const faction_id fid( cmd.faction_id );
            if( guy->world() == nullptr || guy->world()->factions() == nullptr ||
                !guy->world()->factions()->is_valid( fid ) ) {
                return fail_st( core::status_code::invalid_argument,
                                "Invalid NPC faction_id: " + cmd.faction_id );
            }
            guy->set_fac( fid );
        }
        if( cmd.order == protocol::ai_order_kind::idle ) {
            guy->wander_pos.reset();
        } else {
            guy->wander_pos = to_abs( cmd.destination );
        }
    }
    orders_.set_order( {
        rc.handle, cmd.order, cmd.destination, std::max( 0, cmd.radius ), cmd.faction_id
    } );
    return core::status::success();
}

core::status live_zeus_adapter::set_environment( const protocol::set_environment_cmd &cmd )
{
    sim::WorldRuntime *const world = runtime_;
    if( !world ) {
        return fail_st( core::status_code::precondition_failed, "Game instance unavailable" );
    }
    if( !cmd.weather_id.empty() && cmd.weather_id != "auto" &&
        cmd.weather_id != "clear_override" && !weather_type_id( cmd.weather_id ).is_valid() ) {
        return fail_st( core::status_code::invalid_argument,
                        "Invalid weather_id: " + cmd.weather_id );
    }
    ccb::sim::WorldRuntime &rt = *world;
    if( cmd.turn_delta.has_value() ) {
        calendar::set_now( rt, std::max(
                               calendar::turn_zero, calendar::now( rt ) + time_duration::from_turns( *cmd.turn_delta ) ) );
    }
    if( !cmd.weather_id.empty() ) {
        weather_manager &weather = ( *rt.weather() );
        weather.weather_override =
            ( cmd.weather_id == "auto" || cmd.weather_id == "clear_override" )
            ? WEATHER_NULL : weather_type_id( cmd.weather_id );
        weather.set_nextweather( calendar::now( rt ) );
    }
    ccb::domains::game::reset_light_level( rt );
    if( map *const here = rt.primary_map() ) {
        for( int z = here->min_z(); z <= here->max_z(); ++z ) {
            ccb::domains::maps::set_lightmap_cache_dirty( *here, z );
        }
        here->invalidate_visibility_cache();
    }
    return core::status::success();
}

protocol::world_view_snapshot live_zeus_adapter::capture_world_view(
    sim::WorldRuntime *const rt,
    const sim::player_control_modes &ctrl, const int radius ) const
{
    const int r = std::clamp( radius, 1, 20 );
    live_world_adapter world( rt );
    protocol::world_view_snapshot snap;
    snap.turn = world.current_turn();
    snap.origin = ctrl.effective_view_center( world );
    snap.radius = r;
    snap.mode = ctrl.mode();
    snap.active_actor = ctrl.attached_actor();
    if( !rt ) {
        return snap;
    }

    const map &here = rt->current_map();
    for( int dy = -r; dy <= r; ++dy ) {
        for( int dx = -r; dx <= r; ++dx ) {
            const world_coord wc{ snap.origin.x + dx, snap.origin.y + dy, snap.origin.z };
            const tripoint_bub_ms bub = here.get_bub( to_abs( wc ) );
            if( !here.inbounds( bub ) ) {
                continue;
            }
            const field &fld = here.field_at( bub );
            const bool has_fld = fld.field_count() > 0 && fld.displayed_field_type();
            snap.tiles.push_back( {
                wc, here.ter( bub ).id().str(), read_furn_str( here, bub ),
                has_fld ? fld.displayed_field_type().id().str() : std::string(),
                has_fld ? fld.displayed_intensity() : 0,
                static_cast<std::uint8_t>( here.light_at( bub ) ), here.pl_sees( bub, -1 )
            } );
        }
    }

    for( const sim::actor_summary &actor : world.list_actors_near( snap.origin, r ) ) {
        if( actor.pos.z != snap.origin.z ) {
            continue;
        }
        shared_ptr_fast<npc> keep_npc;
        std::string ignored;
        const Character *ch = resolve_character( rt, actor.handle.value, keep_npc, ignored );
        snap.entities.push_back( {
            make_handle( entity_kind::character, actor.handle.value ),
            actor.is_player_avatar ? "avatar" : "npc", actor.name, actor.pos,
            ch ? ch->get_hp() : 0, ch ? ch->get_hp_max() : 0,
            ch ? ch->get_faction_id().str() : std::string()
        } );
    }

    for( const shared_ptr_fast<monster> &mon : ( *rt->creatures() ).get_monsters_list() ) {
        const world_coord mpos = ( mon && !mon->is_dead() ) ? to_wc( mon->pos_abs() ) : world_coord{};
        if( !mon || mon->is_dead() || mpos.z != snap.origin.z ||
            std::abs( mpos.x - snap.origin.x ) > r || std::abs( mpos.y - snap.origin.y ) > r ) {
            continue;
        }
        mon->ensure_uid();
        snap.entities.push_back( {
            make_handle( entity_kind::monster, mon->uid().get_value() ),
            mon->type->id.str(), mon->disp_name(), mpos,
            mon->get_hp(), mon->get_hp_max(), mon->faction.id().str()
        } );
    }
    return snap;
}

live_zeus_adapter &shared_live_zeus_adapter()
{
    return DynamicDataLoader::get_instance()
           .persistent_domain_state<ccb::internal::live_zeus_split::adapter_state>()
           .adapter;
}

} // namespace ccb::session
