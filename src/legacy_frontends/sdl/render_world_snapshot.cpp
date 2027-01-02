#if defined(TILES)

#include "legacy_frontends/sdl/render_world_snapshot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/itype.h"
#include "domains/map/clzones.h"
#include "domains/map/field.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/npc/npc.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/options.h"
#include "domains/systems/profiling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/cata_tiles_snow_water.h"
#include "legacy_frontends/sdl/cata_tiles_subtile.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"
#include "legacy_frontends/sdl/dynamic_tile_capture.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/pixel_minimap.h"
#include "legacy_frontends/sdl/render_world_snapshot_tiles.h"
#include "legacy_frontends/sdl/tile_layer_capture.h"

namespace
{

std::uint64_t vehicle_stable_id( const vehicle &veh ) noexcept
{
    return static_cast<std::uint64_t>( reinterpret_cast<std::uintptr_t>( &veh ) );
}

std::optional<RGBColor> resolve_vpart_tint( const vehicle &veh, const tripoint_rel_ms &mount )
{
    if( !get_option<bool>( "VEHICLE_PART_COLOR" ) ) {
        return std::nullopt;
    }
    const int part_idx = veh.part_displayed_at( mount, true );
    if( part_idx < 0 ) {
        return std::nullopt;
    }
    const vehicle_part &vp = veh.part( part_idx );
    return vp.has_custom_color() ? std::optional<RGBColor>( vp.get_color( true ).fg )
           : vp.info().default_tint_color;
}

std::optional<RGBColor> resolve_subtile_vpart_tint(
    const vehicle &veh, const tripoint_rel_ms &world_rel )
{
    if( !get_option<bool>( "VEHICLE_PART_COLOR" ) ) {
        return std::nullopt;
    }
    const int part_idx = ccb::domains::vehicles::subtile::part_displayed_at_world_tile(
                             veh, world_rel, true, true, true );
    if( part_idx < 0 ) {
        return std::nullopt;
    }
    const vehicle_part &vp = veh.part( part_idx );
    return vp.has_custom_color() ? std::optional<RGBColor>( vp.get_color( true ).fg )
           : vp.info().default_tint_color;
}

using fringe_vpart_map =
    std::unordered_map<tripoint_bub_ms, render_world_snapshot_producer::fringe_vpart_ref>;

void collect_subtile_vehicle_cells(
    const map &here, const vehicle &veh, std::uint32_t &subtile_z_mask,
    fringe_vpart_map &fringe_vparts )
{
    const tripoint_bub_ms veh_bub = veh.pos_bub( here );
    for( const auto &[cell_rel, cell] : veh.world_tile_cells ) {
        const tripoint_bub_ms cell_bub = veh_bub + cell_rel;
        const int cell_layer = here.layer_for_z( cell_bub.z() );
        if( cell_layer >= 0 && cell_layer < 32 ) {
            subtile_z_mask |= ( std::uint32_t{ 1 } << cell_layer );
        }
        if( cell.tier == ccb::domains::vehicles::subtile::tile_occupancy_tier::fringe &&
            !cell.part_indices.empty() && here.inbounds( cell_bub ) ) {
            fringe_vparts.try_emplace(
                cell_bub, render_world_snapshot_producer::fringe_vpart_ref{ &veh, cell_rel } );
        }
    }
}

smooth_lighting::layer_inputs build_layer_inputs( const map &here, const avatar &you, const int z )
{
    const level_cache &ch = here.access_cache( z );
    return smooth_lighting::layer_inputs{
        ch.lightmap_generation, ch.visibility_generation, here.seen_generation(),
        ccb::domains::character::aim_generation( you ),
        ( you.body_state().recoil < MAX_RECOIL ) &&you.mind().last_target_pos.has_value()
    };
}

bool has_contextual_item_match_direct( const tileset &ts, const furn_t &furniture,
                                       const ter_t &terrain )
{
    const auto has_key = [&]( const std::string & k ) {
        return ts.item_layer_data.find( k ) != ts.item_layer_data.end();
    };
    const auto any_flag = [&]( const auto & flags ) {
        return std::any_of( flags.begin(), flags.end(), has_key );
    };
    return has_key( furniture.id.str() ) || any_flag( furniture.get_flags() ) ||
           has_key( terrain.id.str() ) || any_flag( terrain.get_flags() );
}

snow_cover capture_ground_snow_cover( const map &here, const weather_manager &weather,
                                      const tripoint_bub_ms &pos,
                                      std::unordered_map<tripoint_abs_omt, snow_cover> &cache )
{
    if( !here.inbounds( pos ) ) {
        return snow_cover::none;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( here.get_abs( pos ) ) );
    auto [entry, inserted] = cache.try_emplace( cell, snow_cover::none );
    if( inserted ) {
        entry->second = classify_snow( weather.get_snow_depth_mm( cell ) );
    }
    if( entry->second == snow_cover::none ||
        here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ||
        here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos ) ||
        ccb::domains::maps::is_open_air( here, pos ) ||
        ccb::domains::maps::is_roofed( here, pos, false ) ) {
        return snow_cover::none;
    }
    return entry->second;
}

void capture_frame_header( render_world_snapshot_producer &producer, const map &here,
                           const avatar &you, const render_snapshot_capture_request &req,
                           render_world_snapshot &snap )
{
    render_frame_header &hdr = snap.header;
    hdr.snapshot_generation = producer.next_snapshot_gen++;
    hdr.sim_step = ccb::frame_clock::current_sim_step();
    hdr.turn_ticks = to_turn<int>( calendar::turn );
    hdr.season = season_of_year( calendar::turn );
    hdr.foliage_season = foliage_season_of_year( calendar::turn );
    hdr.abs_ms_origin = here.get_abs( tripoint_bub_ms::zero );
    hdr.map_tile_width = here.getmapsize() * SEEX;
    hdr.map_tile_height = here.getmapsize() * SEEY;
    hdr.min_z = here.min_z();
    hdr.max_z = here.max_z();
    hdr.z_origin = here.z_origin();
    hdr.observer_pos = ccb::domains::maps::observer_position( here, you );
    hdr.observer_abs_pos = here.get_abs( hdr.observer_pos );
    hdr.observer_z_range = ccb::domains::maps::observer_z_range( here, you );
    hdr.observer_id = you.getID();
    hdr.player_name_hash = std::hash<std::string> {}( you.identity().name );
    hdr.underwater_view = you.is_underwater();
    hdr.nv_goggles_activated = ccb::domains::character::get_vision_modes( you )[NV_GOGGLES];
    hdr.controlling_vehicle = you.body_state().controlling_vehicle;
    hdr.in_vehicle = you.body_state().in_vehicle;
    hdr.zones_manager_open = g != nullptr && g->is_zones_manager_open();
    hdr.line_pos_seen = req.line_active && you.sees( here, req.line_pos );
    hdr.view_offset = you.mind().view_offset;
    hdr.ter_view_p = g != nullptr ? g->ter_view_p : req.center;
    hdr.veh_dir_indicator = ( hdr.controlling_vehicle && g != nullptr )
                            ? g->get_veh_dir_indicator_location( true )
                            : std::nullopt;
    hdr.vis_vars = here.get_visibility_variables_cache();
    hdr.seen_generation = here.seen_generation();
    hdr.aim_generation = ccb::domains::character::aim_generation( you );
    hdr.aim_cone_active = ( you.body_state().recoil < MAX_RECOIL ) &&
                          you.mind().last_target_pos.has_value();
    hdr.zoom = req.zoom;
    hdr.center = req.center;
    hdr.draw_min_z = req.draw_min_z;
    hdr.captured_o = req.captured_o;
    hdr.min_visible = req.min_visible;
    hdr.max_visible = req.max_visible;
    hdr.screen_min = req.screen_min;
    hdr.screen_max = req.screen_max;
    hdr.viewport_width = req.viewport_width;
    hdr.viewport_height = req.viewport_height;
    hdr.captured_tile_w = req.captured_tile_w;
    hdr.captured_tile_h = req.captured_tile_h;
    hdr.captured_iso = req.captured_iso;

    snap.hud.turn = hdr.turn_ticks;
    snap.hud.hp_cur = you.get_hp();
    snap.hud.hp_max = you.get_hp_max();
    snap.hud.stamina = you.get_stamina();
    snap.hud.stamina_max = you.get_stamina_max();
    snap.hud.focus = you.get_focus();
    snap.hud.moves = you.get_moves();
    snap.hud.in_vehicle = hdr.in_vehicle;
    snap.hud.weather_id = get_weather_const().weather_id.str();
}

std::uint32_t capture_vehicles( render_world_snapshot_producer &producer, map &here,
                                const avatar &you, render_world_snapshot &snap )
{
    snap.vehicles.clear();
    snap.header.camera_subtile_dx = 0.0;
    snap.header.camera_subtile_dy = 0.0;
    std::uint32_t subtile_z_mask = 0U;
    const optional_vpart_position player_ovp = here.veh_at( you.pos_bub() );
    snap.header.player_vehicle_id = player_ovp ? vehicle_stable_id( player_ovp->vehicle() ) : 0;
    auto &next_vehicle_abs = producer.scratch_vehicle_abs;
    auto &next_vehicle_exact = producer.scratch_vehicle_exact;
    auto &next_vehicle_face_deg = producer.scratch_vehicle_face_deg;
    auto &fringe_vparts = producer.scratch_fringe_vparts;
    next_vehicle_abs.clear();
    next_vehicle_exact.clear();
    next_vehicle_face_deg.clear();
    fringe_vparts.clear();
    bool player_in_subtile_seat = false;
    for( const wrapped_vehicle &elem : here.get_vehicles() ) {
        if( elem.v == nullptr ) {
            continue;
        }
        const vehicle &veh = *elem.v;
        const std::uint64_t vid = vehicle_stable_id( veh );
        const bool is_player_veh = ( vid == snap.header.player_vehicle_id );
        const int player_seat_idx = veh.find_passenger_part( you );
        const bool player_inside = player_seat_idx >= 0 ||
                                   ( is_player_veh && snap.header.in_vehicle );
        const tripoint_abs_ms cur_abs = veh.pos_abs();
        if( veh.is_subtile() ) {
            const int layer = here.layer_for_z( cur_abs.z() );
            if( layer >= 0 && layer < 32 ) {
                subtile_z_mask |= ( std::uint32_t{ 1 } << layer );
            }
            collect_subtile_vehicle_cells( here, veh, subtile_z_mask, fringe_vparts );
        }
        double exact_x = static_cast<double>( cur_abs.x() );
        double exact_y = static_cast<double>( cur_abs.y() );
        const double face_deg = units::to_degrees( veh.face.dir() );
        if( veh.is_subtile() ) {
            const rl_vec2d origin_off = veh.coord_translate_exact(
                                            veh.pivot_rotation[0], veh.pivot_anchor[0],
                                            point_rel_ms::zero );
            exact_x = static_cast<double>( cur_abs.x() ) + origin_off.x;
            exact_y = static_cast<double>( cur_abs.y() ) + origin_off.y;
            if( is_player_veh && you.mind().view_offset == tripoint_rel_ms::zero &&
                player_seat_idx >= 0 ) {
                const vehicle_part &seat = veh.part( player_seat_idx );
                snap.header.camera_subtile_dx = seat.world_offset[0].x - seat.precalc[0].x();
                snap.header.camera_subtile_dy = seat.world_offset[0].y - seat.precalc[0].y();
                player_in_subtile_seat = true;
            }
        }
        const auto prev_it = producer.prev_vehicle_abs.find( vid );
        const auto prev_ex_it = producer.prev_vehicle_exact.find( vid );
        const auto prev_face_it = producer.prev_vehicle_face_deg.find( vid );
        const tripoint_abs_ms prev_abs = prev_it != producer.prev_vehicle_abs.end() ? prev_it->second :
                                         cur_abs;
        const std::pair<double, double> prev_ex = prev_ex_it != producer.prev_vehicle_exact.end()
                ? prev_ex_it->second : std::make_pair( exact_x, exact_y );
        const double prev_face_deg = prev_face_it != producer.prev_vehicle_face_deg.end()
                                     ? prev_face_it->second : face_deg;
        const std::shared_ptr<const ccb::domains::vehicles::render_plan::vehicle_render_plan> plan =
            veh.get_render_plan();
        next_vehicle_abs.emplace( vid, cur_abs );
        next_vehicle_exact.emplace( vid, std::make_pair( exact_x, exact_y ) );
        next_vehicle_face_deg.emplace( vid, face_deg );
        snap.vehicles.emplace( vid, render_vehicle_entry{
            vid, cur_abs, prev_abs, exact_x, exact_y, prev_ex.first, prev_ex.second,
            face_deg, prev_face_deg, plan ? plan->revision : veh.render_revision, plan,
            is_player_veh, player_inside, veh.is_subtile()
        } );
    }
    if( !player_in_subtile_seat && !snap.header.in_vehicle &&
        you.mind().view_offset == tripoint_rel_ms::zero ) {
        const tripoint_bub_ms you_pos = you.pos_bub( here );
        const int you_layer = here.layer_for_z( you_pos.z() );
        if( you_layer >= 0 && you_layer < 32 &&
            ( subtile_z_mask & ( std::uint32_t{ 1 } << you_layer ) ) != 0U ) {
            const auto [nx, ny] =
                ccb::domains::vehicles::subtile::compute_fringe_nudge_at( here, you_pos );
            snap.header.camera_subtile_dx = nx;
            snap.header.camera_subtile_dy = ny;
        }
    }
    producer.prev_vehicle_abs.swap( next_vehicle_abs );
    producer.prev_vehicle_exact.swap( next_vehicle_exact );
    producer.prev_vehicle_face_deg.swap( next_vehicle_face_deg );
    return subtile_z_mask;
}

bool has_adjacent_subtile_vehicle( const map &here, const tripoint_bub_ms &cpos )
{
    if( !here.inbounds_z( cpos.z() ) || here.access_cache( cpos.z() ).vehicle_list.empty() ) {
        return false;
    }
    for( const tripoint_bub_ms &nb : here.points_in_radius( cpos, 1 ) ) {
        if( nb == cpos ) {
            continue;
        }
        const optional_vpart_position nvp = here.veh_at( nb );
        if( nvp && nvp->vehicle().is_subtile() ) {
            return true;
        }
    }
    return false;
}

void capture_creatures_index( render_world_snapshot_producer &producer, const map &here,
                              const avatar &you, const std::uint32_t subtile_z_mask,
                              render_world_snapshot &snap )
{
    snap.creatures.clear();
    snap.creature_by_id.clear();
    snap.creature_positions.clear();
    snap.creature_columns.clear();
    if( g == nullptr ) {
        producer.prev_creature_abs.clear();
        producer.prev_creature_subtile.clear();
        return;
    }
    auto &next_creature_abs = producer.scratch_creature_abs;
    auto &next_creature_subtile = producer.scratch_creature_subtile;
    next_creature_abs.clear();
    next_creature_subtile.clear();
    for( Creature &cr : g->all_creatures() ) {
        const tripoint_bub_ms cpos = cr.pos_bub();
        snap.creature_positions.insert( cpos );
        snap.creature_columns.insert( cpos.xy() );

        render_creature_entry entry;
        entry.stable_id = render_creature_stable_id( cr );
        snap.creature_by_id.emplace( entry.stable_id, cpos );
        entry.bub_pos = cpos;
        entry.abs_pos = cr.pos_abs();
        const auto prev_it = producer.prev_creature_abs.find( entry.stable_id );
        entry.prev_abs_pos = prev_it != producer.prev_creature_abs.end()
                             ? prev_it->second : entry.abs_pos;
        next_creature_abs.emplace( entry.stable_id, entry.abs_pos );
        entry.is_avatar = ( &cr == &you );
        if( dynamic_cast<const monster *>( &cr ) != nullptr ) {
            entry.sprite_seed = static_cast<unsigned int>( reinterpret_cast<std::uintptr_t>( &cr ) );
        } else if( const npc *const guy = dynamic_cast<const npc *>( &cr ) ) {
            entry.npc_id = guy->getID().get_value();
        }
        const Character *const ch = cr.as_character();
        const optional_vpart_position ovp = here.veh_at( cpos );
        if( ovp ) {
            const vehicle &veh = ovp->vehicle();
            const int p_idx = ch != nullptr ? veh.find_passenger_part( *ch ) : -1;
            if( p_idx >= 0 ) {
                entry.passenger_vehicle_id = vehicle_stable_id( veh );
            }
            if( veh.is_subtile() ) {
                entry.near_subtile_vehicle = true;
                if( p_idx >= 0 ) {
                    entry.inside_subtile_vehicle = true;
                    entry.has_subtile_offset = true;
                    const vehicle_part &pvp = veh.part( p_idx );
                    entry.subtile_dx = pvp.world_offset[0].x - pvp.precalc[0].x();
                    entry.subtile_dy = pvp.world_offset[0].y - pvp.precalc[0].y();
                    entry.subtile_sort_y = static_cast<float>( cpos.y() + entry.subtile_dy );
                }
            }
        }
        if( !entry.inside_subtile_vehicle && entry.passenger_vehicle_id == 0 ) {
            const int layer = here.layer_for_z( cpos.z() );
            if( layer >= 0 && layer < 32 &&
                ( subtile_z_mask & ( std::uint32_t{ 1 } << layer ) ) != 0U ) {
                const auto [nx, ny] =
                    ccb::domains::vehicles::subtile::compute_fringe_nudge_at( here, cpos );
                if( std::abs( nx ) > 1e-6 || std::abs( ny ) > 1e-6 ) {
                    entry.subtile_dx = nx;
                    entry.subtile_dy = ny;
                    entry.has_subtile_offset = true;
                    entry.near_subtile_vehicle = true;
                    entry.subtile_sort_y = static_cast<float>( cpos.y() + ny );
                }
            }
        }
        if( !entry.near_subtile_vehicle ) {
            entry.subtile_sort_y = static_cast<float>( cpos.y() );
            const int layer = here.layer_for_z( cpos.z() );
            if( layer >= 0 && layer < 32 &&
                ( subtile_z_mask & ( std::uint32_t{ 1 } << layer ) ) != 0U ) {
                entry.near_subtile_vehicle = has_adjacent_subtile_vehicle( here, cpos );
            }
        } else if( !entry.has_subtile_offset ) {
            entry.subtile_sort_y = static_cast<float>( cpos.y() );
        }
        const auto prev_sub_it = producer.prev_creature_subtile.find( entry.stable_id );
        if( prev_sub_it != producer.prev_creature_subtile.end() ) {
            entry.prev_subtile_dx = prev_sub_it->second.first;
            entry.prev_subtile_dy = prev_sub_it->second.second;
        }
        next_creature_subtile.emplace(
            entry.stable_id, std::make_pair( entry.subtile_dx, entry.subtile_dy ) );
        snap.creatures.emplace( cpos, std::move( entry ) );
    }
    producer.prev_creature_abs.swap( next_creature_abs );
    producer.prev_creature_subtile.swap( next_creature_subtile );
}

void capture_light_layers( render_world_snapshot_producer &producer, const map &here,
                           const avatar &you, const view_snapshot &draw_cache,
                           const render_snapshot_capture_request &req,
                           render_world_snapshot &snap )
{
    const int clamped_min_z = std::max( req.draw_min_z, -OVERMAP_DEPTH );
    const int clamped_max_z = std::min( req.center.z(), OVERMAP_HEIGHT );
    smooth_lighting::lightmap_fill_settings settings;
    settings.area = req.light_fill_area;
    settings.vision_threshold = snap.header.vis_vars.vision_threshold;
    settings.tint = req.tint_overlay_enabled;
    settings.masks = req.smooth_filtered;

    for( int z = clamped_min_z; z <= clamped_max_z; ++z ) {
        const int layer = z + OVERMAP_DEPTH;
        render_light_z_slice &slice = snap.light_layers[layer];
        slice.z = z;
        if( !draw_cache.is_z_populated( z ) ) {
            slice.has_colored_lights = false;
            slice.encoded = false;
            slice.texels.reset();
            slice.colored_cells.reset();
            continue;
        }
        const level_cache &zlev_cache = here.access_cache( z );
        slice.inputs = build_layer_inputs( here, you, z );
        slice.has_colored_lights = zlev_cache.has_colored_lights;
        slice.encoded = false;
        slice.texels.reset();
        slice.colored_cells.reset();

        if( req.smooth_lighting_requested && here.z_origin() == 0 ) {
            const bool settings_covered =
                producer.cached_light_settings[layer].has_value() &&
                producer.cached_light_settings[layer]->same_non_area( settings ) &&
                smooth_lighting::area_covers( producer.cached_light_settings[layer]->area,
                                              settings.area );
            if( settings_covered && producer.cached_light_texels[layer] &&
                producer.cached_light_inputs[layer] == slice.inputs ) {
                slice.encoded = true;
                slice.encoded_settings = *producer.cached_light_settings[layer];
                slice.texels = producer.cached_light_texels[layer];
            } else {
                auto encoded = std::make_shared<std::vector<smooth_lighting::lightmap_texel>>();
                smooth_lighting::encode_lightmap_layer( here, z, settings, *encoded );
                producer.cached_light_inputs[layer] = slice.inputs;
                producer.cached_light_settings[layer] = settings;
                producer.cached_light_texels[layer] = encoded;
                slice.encoded = true;
                slice.encoded_settings = settings;
                slice.texels = std::move( encoded );
            }
        }

        if( zlev_cache.has_colored_lights && req.tint_overlay_enabled ) {
            if( producer.cached_colored_cells[layer] &&
                producer.cached_color_light_gen[layer] == zlev_cache.lightmap_generation ) {
                slice.colored_cells = producer.cached_colored_cells[layer];
            } else {
                auto colored = std::make_shared <
                               std::unordered_map<point_bub_ms, render_colored_light_cell >> ();
                for( int x = 0; x < MAPSIZE_X; ++x ) {
                    for( int y = 0; y < MAPSIZE_Y; ++y ) {
                        const light_color_rgb &lc = zlev_cache.light_color_cache[x][y];
                        if( lc.is_colored() ) {
                            colored->emplace(
                                point_bub_ms( x, y ),
                            render_colored_light_cell{
                                { lc.r, lc.g, lc.b },
                                zlev_cache.lm[x][y].max()
                            } );
                        }
                    }
                }
                producer.cached_color_light_gen[layer] = zlev_cache.lightmap_generation;
                producer.cached_colored_cells[layer] = colored;
                slice.colored_cells = std::move( colored );
            }
        }
    }
}

bool try_capture_fringe_subtile_vpart(
    const tripoint_bub_ms &pos, avatar &you, const tile_render_info &tri,
    tile_render_info::sprite *const var,
    const fringe_vpart_map &fringe_vparts )
{
    if( fringe_vparts.empty() ) {
        return false;
    }
    const auto fit = fringe_vparts.find( pos );
    if( fit == fringe_vparts.end() || fit->second.veh == nullptr ) {
        return false;
    }
    const vehicle &veh = *fit->second.veh;
    const tripoint_rel_ms &world_rel = fit->second.world_rel;
    capture_subtile_vpart( veh, world_rel, you, tri, var,
                           resolve_subtile_vpart_tint( veh, world_rel ) );
    if( var->vpart_content.is_null() ) {
        return false;
    }
    var->vpart_vehicle_id = vehicle_stable_id( veh );
    const int disp_idx = ccb::domains::vehicles::subtile::part_displayed_at_world_tile(
                             veh, world_rel, true, true, true );
    if( disp_idx >= 0 ) {
        var->vpart_mount_pos = veh.part( disp_idx ).mount;
    } else if( const auto *cell = veh.find_world_tile_cell( world_rel );
               cell != nullptr && !cell->part_indices.empty() ) {
        var->vpart_mount_pos = veh.part( cell->part_indices.front() ).mount;
    }
    var->has_subtile_vehicle = true;
    return true;
}

void capture_dynamic_tile_entry( map &here, avatar &you, const weather_manager &weather,
                                 const creature_tracker &creatures,
                                 const render_snapshot_capture_request &req,
                                 const bool elevation_active, const bool zones_open,
                                 const bool legacy_no_fog, const bool nv_active,
                                 const bool has_vehicles_on_z, const bool has_veh_ladders_on_z,
                                 const int cur_z,
                                 const std::unordered_map<tripoint_bub_ms,
                                 render_world_snapshot_producer::fringe_vpart_ref> &fringe_vparts,
                                 std::unordered_map<tripoint_abs_omt, snow_cover> &snow_cache,
                                 std::unordered_map<tripoint_bub_ms, memorized_tile> *mem_builder,
                                 tile_render_info &tri, render_world_snapshot &snap )
{
    tile_render_info::sprite *const var = &std::get<tile_render_info::sprite>( tri.var );
    const tripoint_bub_ms &pos = tri.view.pos;

    var->dont_draw_lower_floor = ccb::domains::maps::dont_draw_lower_floor( here, pos );
    var->has_revivable_corpse = false;
    var->ground_snow = 0;
    var->relief_shade = 0;

    point_sm_ms local;
    const submap *const sm = here.inbounds( pos ) ? here.unsafe_get_submap_at( pos, local ) : nullptr;
    const memorized_tile *mem_tile = nullptr;
    if( !var->invisible[0] ) {
        if( sm != nullptr && sm->field_count == 0 ) {
            var->set_field_content( fd_null, 0 );
        } else {
            const field &f = here.field_at( pos );
            const field_type_id disp_fld = f.displayed_field_type();
            var->set_field_content( disp_fld ? disp_fld : fd_null,
                                    disp_fld ? f.displayed_intensity() : 0 );
        }
        if( ccb::domains::maps::sees_some_items( here, pos, you ) ) {
            const int count = sm != nullptr
                              ? static_cast<int>( const_maptile( sm, local ).get_item_count() )
                              : static_cast<int>( here.maptile_at( pos ).get_item_count() );
            if( count > 0 ) {
                const maptile tile = here.maptile_at( pos );
                const item &itm = tile.get_uppermost_item();
                const mtype *const mon = ccb::domains::items::get_mtype( itm );
                var->set_item_content(
                    itm.typeId(),
                    mon ? mon->id : mtype_id::NULL_ID(),
                    ccb::domains::items::has_itype_variant( itm ) ?
                    ccb::domains::items::itype_variant( itm ).id : std::string{},
                    count, true, itm.get_color_grading_mask() );
                for( const item &ground_item : here.i_at( pos ) ) {
                    if( ccb::domains::items::can_revive( ground_item ) ) {
                        var->has_revivable_corpse = true;
                        break;
                    }
                }
            } else {
                var->set_item_content( itype_id::NULL_ID(), mtype_id::NULL_ID(),
                                       std::string{}, count, true );
            }
        } else {
            var->set_item_content( itype_id::NULL_ID(), mtype_id::NULL_ID(),
                                   std::string{}, 0, false );
        }
        if( cur_z >= 0 ) {
            var->ground_snow = static_cast<std::uint8_t>(
                                   capture_ground_snow_cover( here, weather, pos, snow_cache ) );
            if( cur_z == 0 && elevation_active ) {
                const int shade = north_america::surface_relief_shade(
                                      north_america::surface_slope( here, pos ) );
                var->relief_shade = static_cast<std::int8_t>( std::clamp( shade, -127, 127 ) );
            }
        }
    } else {
        mem_tile = &ccb::domains::character::get_memorized_tile( you, here.get_abs( pos ) );
        if( mem_builder != nullptr ) {
            mem_builder->emplace( pos, *mem_tile );
        }
    }

    // Vehicle part capture
    bool vpart_set = false;
    if( req.vpart_override != nullptr && !req.vpart_override->empty() ) {
        const auto ov = req.vpart_override->find( pos );
        if( ov != req.vpart_override->end() && std::get<0>( ov->second ) ) {
            const char part_mod = std::get<1>( ov->second );
            var->set_vpart_content( std::get<0>( ov->second ),
                                    part_mod == 1 ? open_ : part_mod == 2 ? broken : 0,
                                    angle_to_dir4( std::get<2>( ov->second ) - 270_degrees ),
                                    std::string{}, std::string{}, std::get<3>( ov->second ) != 0,
                                    std::nullopt );
            vpart_set = true;
        }
    }
    if( !vpart_set ) {
        if( !var->invisible[0] ) {
            if( has_vehicles_on_z ) {
                const optional_vpart_position ovp = here.veh_at( pos );
                if( ovp ) {
                    const vehicle &veh = ovp->vehicle();
                    if( veh.is_subtile() ) {
                        capture_subtile_vpart( ovp, you, tri, var, resolve_vpart_tint( veh, ovp->mount_pos3() ) );
                        if( !var->vpart_content.is_null() ) {
                            var->vpart_vehicle_id = vehicle_stable_id( veh );
                            var->vpart_mount_pos = ovp->mount_pos();
                            var->has_subtile_vehicle = true;
                            vpart_set = true;
                        }
                    } else {
                        const vpart_display vd =
                            ccb::domains::vehicles::interaction::get_display_of_tile( veh, ovp->mount_pos3() );
                        if( !vd.id.is_null() ) {
                            var->set_vpart_content(
                                vd.id, vd.is_open ? open_ : vd.is_broken ? broken : 0,
                                angle_to_dir4( veh.face.dir() - 270_degrees ),
                                vd.variant.id, vd.carried_furn, vd.has_cargo,
                                resolve_vpart_tint( veh, ovp->mount_pos3() ) );
                            var->vpart_vehicle_id = vehicle_stable_id( veh );
                            var->vpart_mount_pos = ovp->mount_pos();
                            vpart_set = true;
                        }
                    }
                }
            }
            if( !vpart_set ) {
                vpart_set = try_capture_fringe_subtile_vpart( pos, you, tri, var, fringe_vparts );
            }
        } else {
            const memorized_tile &t = mem_tile != nullptr
                                      ? *mem_tile
                                      : ccb::domains::character::get_memorized_tile(
                                          you, here.get_abs( pos ) );
            std::string_view tid = string_starts_with( t.get_dec_id(), "vp_" )
                                   ? t.get_dec_id() : std::string_view{};
            if( !tid.empty() ) {
                std::string_view tvar;
                const std::size_t sep = tid.find( vehicles::variant_separator );
                if( sep != std::string::npos ) {
                    tvar = tid.substr( sep + 1 );
                    tid = tid.substr( 0, sep );
                }
                var->set_vpart_content(
                    vpart_id( std::string( tid ) ), t.get_dec_subtile(),
                    t.get_dec_rotation(), std::string( tvar ), std::string{}, false, std::nullopt );
                capture_memorized_subtile_vparts( t, tri, var );
                if( !var->subtile_vparts.empty() ) {
                    var->has_subtile_vehicle = true;
                }
                vpart_set = true;
            } else if( !t.get_vehicle_parts().empty() ) {
                var->set_vpart_content( vpart_id::NULL_ID(), 0, 0, std::string{}, std::string{},
                                        false, std::nullopt );
                capture_memorized_subtile_vparts( t, tri, var );
                var->has_subtile_vehicle = true;
                vpart_set = true;
            }
        }
    }
    if( !vpart_set ) {
        var->set_vpart_content( vpart_id::NULL_ID(), 0, 0, std::string{}, std::string{}, false,
                                std::nullopt );
    }

    // Sparse dynamic extras (fields, contextual items, zone marks)
    const bool fld_overridden = req.field_override != nullptr && !req.field_override->empty() &&
                                req.field_override->find( pos ) != req.field_override->end();
    const bool it_overridden = req.item_override != nullptr && !req.item_override->empty() &&
                               req.item_override->find( pos ) != req.item_override->end();
    const bool has_field_or_item = fld_overridden || static_cast<bool>( var->field_content ) ||
                                   it_overridden || ( !var->invisible[0] && var->sees_items &&
                                           var->item_count > 0 );
    std::string zone_mark;
    if( zones_open && !var->invisible[0] ) {
        const zone_data *const zone = get_zone_manager().get_bottom_zone( here.get_abs( pos ) );
        if( zone != nullptr && zone->has_options() ) {
            const mark_option *const opt = dynamic_cast<const mark_option *>( &zone->options() );
            if( opt != nullptr && !opt->get_mark().empty() ) {
                zone_mark = opt->get_mark();
            }
        }
    }
    if( has_field_or_item || !zone_mark.empty() ) {
        render_dynamic_tile_extras extras;
        extras.zone_mark = std::move( zone_mark );
        if( has_field_or_item ) {
            static const std::map<tripoint_bub_ms, field_type_id> empty_field_ov;
            const auto &fov = req.field_override != nullptr ? *req.field_override : empty_field_ov;
            extras.fields = capture_field_render_views(
                                here, pos, var->field_content, var->invisible, fov );
            const bool has_fields_ctx = !extras.fields.empty() && !fld_overridden;
            const bool check_items = !var->invisible[0] && var->sees_items && var->item_count > 0 &&
                                     req.tileset_ptr != nullptr &&
                                     !req.tileset_ptr->item_layer_data.empty();
            if( has_fields_ctx ) {
                extras.tile_ctx = capture_dynamic_tile_context( here, pos );
                if( check_items &&
                    has_contextual_item_match_direct(
                        *req.tileset_ptr,
                        sm != nullptr ? const_maptile( sm, local ).get_furn_t()
                        : here.maptile_at( pos ).get_furn_t(),
                        sm != nullptr ? const_maptile( sm, local ).get_ter_t()
                        : here.maptile_at( pos ).get_ter_t() ) ) {
                    extras.item_layers = capture_item_layer_views( here, pos );
                }
            } else if( check_items ) {
                const const_maptile tile = sm != nullptr ? const_maptile( sm, local )
                                           : static_cast<const map &>( here ).maptile_at( pos );
                if( has_contextual_item_match_direct(
                        *req.tileset_ptr, tile.get_furn_t(), tile.get_ter_t() ) ) {
                    extras.tile_ctx = capture_dynamic_tile_context( here, pos );
                    extras.item_layers = capture_item_layer_views( here, pos );
                }
            }
        }
        snap.dynamic_extras.emplace_back( pos, std::move( extras ) );
    }

    // Creature render view & overhead shadow capture (only for on-screen tiles)
    const auto crit_it = snap.creatures.find( pos );
    if( crit_it != snap.creatures.end() ) {
        const Creature *const critter = creatures.creature_at( pos, true );
        if( var->invisible[0] ) {
            if( !crit_it->second.invisible_view ) {
                crit_it->second.invisible_view =
                    capture_creature_render_view( here, you, critter, pos, true );
            }
        } else {
            if( !crit_it->second.visible_view ) {
                crit_it->second.visible_view =
                    capture_creature_render_view( here, you, critter, pos, false );
            }
        }
    } else if( req.do_draw_shadow && !var->invisible[0] && var->dont_draw_lower_floor &&
               snap.creature_columns.find( pos.xy() ) != snap.creature_columns.end() ) {
        ccb::legacy_frontends::sdl_snapshot::capture_above_shadow_for_tile(
            here, you, pos, snap.header.observer_pos.z(),
            snap.header.observer_z_range, creatures, snap );
    }

    ccb::legacy_frontends::sdl_snapshot::capture_tile_override_layers(
        here, you, tri, *var, req, legacy_no_fog, nv_active,
        has_veh_ladders_on_z, snap );
}

} // namespace

std::uint64_t render_creature_stable_id( const Creature &cr ) noexcept
{
    if( const Character *const ch = cr.as_character() ) {
        return ( std::uint64_t{ 1 } << 62 ) |
               static_cast<std::uint64_t>( ch->getID().get_value() );
    }
    return static_cast<std::uint64_t>( reinterpret_cast<std::uintptr_t>( &cr ) );
}

void capture_and_publish_render_world_snapshot(
    render_world_snapshot_producer &producer,
    map &here,
    avatar &you,
    const view_snapshot &draw_cache,
    const render_snapshot_capture_request &req )
{
    CATA_PROFILE_SCOPE_NAMED( "tiles.capture_render_snapshot" );
    render_world_snapshot &snap = producer.channel.writer_buffer();
    capture_frame_header( producer, here, you, req, snap );
    const std::uint32_t subtile_z_mask = capture_vehicles( producer, here, you, snap );
    capture_creatures_index( producer, here, you, subtile_z_mask, snap );
    capture_light_layers( producer, here, you, draw_cache, req, snap );

    if( snap.synced_draw_cache_generation != draw_cache.generation ) {
        snap.draw_points_cache.origin = draw_cache.origin;
        snap.draw_points_cache.observer_z = draw_cache.observer_z;
        snap.draw_points_cache.size = draw_cache.size;
        snap.draw_points_cache.observer = draw_cache.observer;
        snap.draw_points_cache.generation = draw_cache.generation;
        snap.draw_points_cache.has_populated_z_mask = draw_cache.has_populated_z_mask;
        snap.draw_points_cache.populated_min_z = draw_cache.populated_min_z;
        snap.draw_points_cache.populated_z_mask = draw_cache.populated_z_mask;
        snap.draw_points_cache.tiles.copy_from( draw_cache.tiles );
        snap.synced_draw_cache_generation = draw_cache.generation;
    }

    snap.upper_wall_points = req.upper_wall_points;
    snap.overlay_strings = req.overlay_strings;
    snap.color_blocks = req.color_blocks;
    snap.z_any_tile_range = req.z_any_tile_range;
    snap.light_fill_area = req.light_display_area;
    snap.graffiti_override = req.graffiti_override;
    snap.trap_override = req.trap_override;
    snap.field_override = req.field_override;
    snap.item_override = req.item_override;
    snap.vpart_override = req.vpart_override;
    snap.monster_override = req.monster_override;

    snap.above_shadows.clear();
    snap.dynamic_extras.clear();
    snap.override_views.clear();

    const bool rebuild_memory = !producer.cached_memory_tiles ||
                                producer.cached_memory_gen != draw_cache.generation;
    std::shared_ptr<std::unordered_map<tripoint_bub_ms, memorized_tile>> mem_map;
    if( rebuild_memory ) {
        mem_map = std::make_shared<std::unordered_map<tripoint_bub_ms, memorized_tile>>();
        mem_map->reserve( 1024 );
    }

    const weather_manager &weather = get_weather_const();
    const creature_tracker &creatures = get_creature_tracker();
    const bool elevation_active = north_america::elevation_active( here.world() );
    const bool zones_open = snap.header.zones_manager_open;
    const bool legacy_no_fog = snap.header.observer_z_range == 0;
    const bool nv_active = snap.header.nv_goggles_activated;
    auto &snow_cache = producer.scratch_snow_cache;
    snow_cache.clear();

    for( int zlevel = req.center.z(); zlevel >= req.draw_min_z; --zlevel ) {
        if( !snap.draw_points_cache.is_z_populated( zlevel ) ) {
            continue;
        }
        const bool has_vehicles_on_z = !here.access_cache( zlevel ).vehicle_list.empty();
        const bool has_veh_ladders_on_z =
            ccb::legacy_frontends::sdl_snapshot::has_vehicle_ladders_on_z( here, zlevel );
        for( int row = req.min_row; row < req.max_row; ++row ) {
            draw_points_cache_t::row_vec *points = snap.draw_points_cache.tiles[zlevel].find( row );
            if( points == nullptr ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                capture_dynamic_tile_entry(
                    here, you, weather, creatures, req, elevation_active, zones_open,
                    legacy_no_fog, nv_active, has_vehicles_on_z, has_veh_ladders_on_z, zlevel,
                    producer.scratch_fringe_vparts, snow_cache, mem_map.get(),
                    ( *points )[index], snap );
            }
        }
    }

    if( rebuild_memory ) {
        producer.cached_memory_gen = draw_cache.generation;
        producer.cached_memory_tiles = mem_map;
    }
    snap.memory_tiles = producer.cached_memory_tiles;
    snap.footstep_markers = sounds::get_footstep_markers();
    snap.vehicle_guidance_points.clear();
    if( snap.header.controlling_vehicle && here.world() != nullptr ) {
        snap.vehicle_guidance_points =
            ccb::domains::game::get_vehicle_guidance_points( *here.world() ).guides;
    }
    snap.weather_overlay = req.weather_overlay;

    if( req.capture_minimap ) {
        const tripoint_bub_ms mm_center( snap.header.observer_pos.xy(), snap.header.ter_view_p.z() );
        snap.minimap = capture_minimap_snapshot(
                           here, you, creatures, mm_center, req.minimap_brightness,
                           producer.cached_minimap_key, producer.cached_minimap );
    } else {
        snap.minimap = producer.cached_minimap;
    }
    if( req.sidebar ) {
        producer.cached_sidebar = req.sidebar;
    }
    snap.sidebar = producer.cached_sidebar;

    const auto sort_by_pos = []( auto & vec ) {
        if( vec.size() > 1U ) {
            std::sort( vec.begin(), vec.end(), []( const auto & a, const auto & b ) {
                return tripoint_bub_ms_less{}( a.first, b.first );
            } );
        }
    };
    sort_by_pos( snap.above_shadows );
    sort_by_pos( snap.dynamic_extras );
    sort_by_pos( snap.override_views );
    producer.scratch_fringe_vparts.clear();
    producer.channel.publish();
}

#endif // TILES
