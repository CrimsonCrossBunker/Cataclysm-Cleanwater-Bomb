#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"


#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/vehicles/vehicle_part_location.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <unordered_set>

#include "domains/game/action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"



std::unique_ptr<iuse_actor> message_iuse::clone() const
{
    return std::make_unique<message_iuse>( *this );
}

void message_iuse::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "name", name );
    optional( obj, false, "message", message );
}

std::optional<int> message_iuse::use( Character *p, item &it,
                                      map *here, const tripoint_bub_ms &pos ) const
{
    if( !p ) {
        return std::nullopt;
    }

    // TODO: Use map aware 'sees' when available.
    if( p->sees( *here, pos ) && !message.empty() ) {
        p->add_msg_if_player( m_info, message.translated(), it.tname() );
    }

    return 0;
}

std::string message_iuse::get_name() const
{
    if( !name.empty() ) {
        return name.translated();
    }
    return iuse_actor::get_name();
}

namespace
{
// Prompt the player to pick a paint color from the named-color palette.
// Returns std::nullopt if the player cancels.
std::optional<RGBColor> paint_vehicle_select_color( ccb::sim::WorldRuntime *const world )
{
    const std::unordered_map<RGBColor, std::string> named = RGBColor::get_all_named_colors();
    std::vector<std::pair<RGBColor, std::string>> colors( named.begin(), named.end() );
    for( auto &entry : colors ) {
        entry.second = entry.first.friendly_name();
    }
    std::sort( colors.begin(), colors.end(),
    []( const std::pair<RGBColor, std::string> &a, const std::pair<RGBColor, std::string> &b ) {
        return localized_compare( a.second, b.second );
    } );

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( colors.size() );
    for( std::size_t i = 0; i < colors.size(); ++i ) {
        options.push_back( { std::to_string( i ), colors[i].second, true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::paint_vehicle_color", _( "Choose paint color" ), std::move( options ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= colors.size() ) {
        return std::nullopt;
    }
    return colors[*ans->selected_index].first;
}

int paint_vehicle_box( map &here, vehicle *const target, const tripoint_bub_ms &p1,
                       const tripoint_bub_ms &p2, const RGBColor &color, const float charge_cost,
                       const int ammo, std::unordered_set<vehicle *> &painted_vehicles,
                       float &charges_used )
{
    int painted = 0;
    std::unordered_set<int64_t> visited_parts;
    for( const tripoint_bub_ms &pt : here.points_in_rectangle( p1, p2 ) ) {
        if( charges_used + charge_cost > static_cast<float>( ammo ) ) {
            break;
        }
        const optional_vpart_position ovp = here.veh_at( pt );
        if( !ovp.has_value() || ( target != nullptr && &ovp->vehicle() != target ) ) {
            continue;
        }
        vehicle &veh = ovp->vehicle();
        std::vector<int> candidates;
        if( veh.is_subtile() ) {
            candidates = veh.parts_at_world_tile( veh.part( ovp->part_index() ).precalc[0] );
        } else if( const std::optional<vpart_reference> displayed = ovp->part_displayed() ) {
            candidates.push_back( static_cast<int>( displayed->part_index() ) );
        }
        for( int index : candidates ) {
            if( charges_used + charge_cost > static_cast<float>( ammo ) ) {
                break;
            }
            vehicle_part &vp = veh.part( index );
            const vpart_info &info = vp.info();
            if( vp.removed || vp.is_fake || vp.hidden || info.has_flag( "NO_PAINT" ) ||
                info.location->z_order < 0 || veh.part_hidden_by_hood( index ) ||
                !visited_parts.insert( vp.get_base().uid().get_value() ).second ||
                ( vp.has_custom_color() && vp.get_color().fg == color ) ) {
                continue;
            }
            vp.set_color( color, color );
            painted_vehicles.insert( &veh );
            charges_used += charge_cost;
            painted += 1;
        }
    }
    return painted;
}
} // namespace

std::unique_ptr<iuse_actor> paint_vehicle::clone() const
{
    return std::make_unique<paint_vehicle>( *this );
}

void paint_vehicle::load( const JsonObject &obj, const std::string & )
{
    charge_cost = obj.get_float( "charge_cost", charge_cost );
}

ret_val<void> paint_vehicle::can_use( const Character &, const item &it, map *,
                                      const tripoint_bub_ms & ) const
{
    if( it.ammo_remaining() < 1 ) {
        return ret_val<void>::make_failure( _( "The %s is out of paint." ), it.tname() );
    }
    return ret_val<void>::make_success();
}

std::optional<int> paint_vehicle::use( Character *p, item &it, map *here,
                                       const tripoint_bub_ms &pos ) const
{
    if( p == nullptr || here == nullptr ) {
        return std::nullopt;
    }

    // Ask the player which color to spray before choosing where.
    const std::optional<RGBColor> chosen = paint_vehicle_select_color( p->world() );
    if( !chosen.has_value() ) {
        return std::nullopt;
    }
    const RGBColor color = chosen.value();

    // Two-corner rectangular area selection via non-blocking ChoiceSpec.
    const tripoint_abs_ms center_abs = here->get_abs( pos );
    ccb::protocol::ChoiceSpec first_spec = ccb::protocol::ChoiceSpec::target_coord(
            "iuse_actor::paint_vehicle_corner1", _( "Select first corner." ) );
    first_spec.suggested_target = ccb::protocol::world_coord{
        center_abs.x(), center_abs.y(), center_abs.z()
    };
    const ccb::protocol::ChoiceAnswer *const first_ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                std::move( first_spec ) );
    if( !first_ans || first_ans->cancelled || !first_ans->target_coord ) {
        return std::nullopt;
    }
    look_around_result first;
    first.position = here->get_bub( tripoint_abs_ms(
                                        first_ans->target_coord->x, first_ans->target_coord->y, first_ans->target_coord->z ) );

    ccb::protocol::ChoiceSpec second_spec = ccb::protocol::ChoiceSpec::target_coord(
            "iuse_actor::paint_vehicle_corner2", _( "Select second corner." ) );
    second_spec.suggested_target = *first_ans->target_coord;
    const ccb::protocol::ChoiceAnswer *const second_ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                std::move( second_spec ) );
    if( !second_ans || second_ans->cancelled || !second_ans->target_coord ) {
        return std::nullopt;
    }
    look_around_result second;
    second.position = here->get_bub( tripoint_abs_ms(
                                         second_ans->target_coord->x, second_ans->target_coord->y, second_ans->target_coord->z ) );

    // Restrict to the vehicle under the first corner (if any), so an area that
    // overlaps two vehicles only paints the one the player aimed at.
    vehicle *target = nullptr;
    const optional_vpart_position ovp_start = here->veh_at( first.position.value() );
    if( ovp_start.has_value() ) {
        target = &ovp_start->vehicle();
    }

    // Recolor every paintable displayed part inside the box, spending one unit of
    // paint per part and stopping once the can runs dry.
    const int ammo = it.ammo_remaining();
    float charges_used = 0.0f;
    std::unordered_set<vehicle *> painted_vehicles;
    const int painted = paint_vehicle_box( *here, target, first.position.value(),
                                           second.position.value(), color, charge_cost,
                                           ammo, painted_vehicles, charges_used );

    if( painted == 0 ) {
        p->add_msg_if_player( m_info, _( "There is nothing there you can paint." ) );
        return 0;
    }

    for( vehicle *const veh : painted_vehicles ) {
        for( const tripoint_abs_ms &position : veh->get_points() ) {
            if( here->inbounds( position ) ) {
                ccb::domains::maps::memory_cache_dec_set_dirty(
                    *here, here->get_bub( position ), true );
            }
        }
    }
    p->mod_moves( -to_moves<int>( 30_seconds ) * painted );
    p->add_msg_if_player( m_info, _( "You paint %d vehicle part(s) %s." ), painted,
                          color.friendly_name() );
    // The return value is spent as paint charges by the use framework
    // (Character::invoke_item -> activation_consume).
    return std::max( 1, static_cast<int>( std::ceil( charges_used ) ) );
}

std::unique_ptr<iuse_actor> mp3_iuse::clone() const
{
    return std::make_unique<mp3_iuse>( *this );
}

void mp3_iuse::load( const JsonObject &jo, const std::string & )
{
    mandatory( jo, false, "transform", transform );
    mandatory( jo, false, "activate", activate );
    mandatory( jo, false, "message", msg );
}

std::optional<int> mp3_iuse::use( Character *p, item &it, map *, const tripoint_bub_ms & ) const
{
    if( !p ) {
        return std::nullopt;
    }
    if( activate ) {
        if( !ccb::domains::items::ammo_sufficient( it,  p ) ) {
            p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it.tname() );
        } else if( p->cache_has_item_with( "active_MP3_ON", &item::is_active, []( const item & q ) {
        return q.type->has_tick( "MP3_ON" );
        } ) ) {
            p->add_msg_if_player( m_info, _( "You are already listening to music!" ) );
        } else {
            p->add_msg_if_player( m_info, msg.translated() );
            it.convert( transform, p ).active = true;
            p->mod_moves( -200 );
        }
        return 1;
    } else {
        p->add_msg_if_player( msg.translated() );
        it.convert( transform, p ).active = false;
        p->mod_moves( -200 );
        if( p->world() != nullptr && p == p->world()->primary_character() ) {
            ccb::sim::session::deactivate_music_id( ccb::sim::session::SoundMusicId::mp3 );
        }
    }

    return 0;
}

std::string mp3_iuse::get_name() const
{
    return activate ? _( "Play music" ) : _( "Turn off music" );
}

std::unique_ptr<iuse_actor> sound_iuse::clone() const
{
    return std::make_unique<sound_iuse>( *this );
}

static const map *resolve_bubble_map( const map *here, const Character *source = nullptr )
{
    if( here != nullptr && here->world() != nullptr ) {
        return &here->bubble_map();
    }
    if( source != nullptr && source->world() != nullptr ) {
        return &source->bubble_map();
    }
    return nullptr;
}

void sound_iuse::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "name", name );
    optional( obj, false, "sound_message", sound_message );
    optional( obj, false, "sound_volume", sound_volume, 0 );
    optional( obj, false, "sound_type", sound_type, enum_flags_reader<sounds::sound_t> { "alarm" } );
    optional( obj, false, "sound_id", sound_id, "misc" );
    optional( obj, false, "sound_variant", sound_variant, "default" );
}

std::optional<int> sound_iuse::use( Character *, item &,
                                    map *here, const tripoint_bub_ms &pos ) const
{
    const map *bubble_map = resolve_bubble_map( here );

    if( bubble_map != nullptr && here != nullptr && bubble_map->inbounds( here->get_abs( pos ) ) ) {
        sounds::sound( bubble_map->world(), bubble_map->get_bub( here->get_abs( pos ) ), sound_volume,
                       sound_type, sound_message.translated(), true, sound_id, sound_variant );
    }
    return 0;
}

std::string sound_iuse::get_name() const
{
    if( !name.empty() ) {
        return name.translated();
    }
    return iuse_actor::get_name();
}

std::unique_ptr<iuse_actor> explosion_iuse::clone() const
{
    return std::make_unique<explosion_iuse>( *this );
}

// For an explosion (which releases some kind of gas), this function
// calculates the points around that explosion where to create those
// gas fields.
// Those points must have a clear line of sight and a clear path to
// the center of the explosion.
// They must also be passable.
static std::vector<tripoint_bub_ms> points_for_gas_cloud( map *here, const tripoint_bub_ms &center,
        int radius )
{
    std::vector<tripoint_bub_ms> result;
    for( const tripoint_bub_ms &p : closest_points_first( center, radius ) ) {
        if( here->impassable( p ) ) {
            continue;
        }
        if( p != center ) {
            if( !here->clear_path( center, p, radius, 1, 100 ) ) {
                // Can not splatter gas from center to that point, something is in the way
                continue;
            }
        }
        result.push_back( p );
    }
    return result;
}

void explosion_iuse::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "effects", ammo_effects, auto_flags_reader<ammo_effect_str_id> {} );
    optional( obj, false, "explosion", explosion );
    optional( obj, false, "draw_explosion_radius", draw_explosion_radius, -1 );
    optional( obj, false, "draw_explosion_color", draw_explosion_color, nc_color_reader{}, c_white );
    optional( obj, false, "do_flashbang", do_flashbang, false );
    optional( obj, false, "flashbang_player_immune", flashbang_player_immune, false );
    optional( obj, false, "fields_radius", fields_radius, -1 );
    if( obj.has_member( "fields_type" ) || fields_radius > 0 ) {
        mandatory( obj, false, "fields_type", fields_type );
    }
    optional( obj, false, "fields_min_intensity", fields_min_intensity, 1 );
    // this should happen in finalize, fields_type is not necessarily loaded
    optional( obj, false, "fields_max_intensity", fields_max_intensity,
              fields_type->get_max_intensity() );
    optional( obj, false, "emp_blast_radius", emp_blast_radius, -1 );
    optional( obj, false, "scrambler_blast_radius", scrambler_blast_radius, -1 );
}

std::optional<int> explosion_iuse::use( Character *p, item &it, map *here,
                                        const tripoint_bub_ms &pos ) const
{
    ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr ) ? p->world()
        : ( here != nullptr ? here->world() : nullptr );
    if( world == nullptr ) {
        throw std::logic_error( "explosion_iuse::use requires bound WorldRuntime" );
    }
    Character &player_character = world->player();
    Character *source = p;
    if( it.has_var( "last_act_by_char_id" ) ) {
        character_id thrower( it.get_var( "last_act_by_char_id", 0 ) );
        if( thrower == player_character.getID() ) {
            source = &player_character;
        } else {
            source = world->creatures() != nullptr ? world->creatures()->find_npc( thrower ) : nullptr;
        }
    }

    if( explosion.power >= 0.0f ) {
        explosion_handler::explosion( source, here, pos, explosion );
    }

    apply_ammo_effects( world, source, pos, ammo_effects, 0 );

    const map *bubble_map = resolve_bubble_map( here, source );

    // todo: potentially move all this custom explosion stuff to json ammo_effects?
    if( draw_explosion_radius >= 0 && bubble_map != nullptr &&
        bubble_map->inbounds( here->get_abs( pos ) ) ) {
        explosion_handler::draw_explosion( bubble_map->get_bub( here->get_abs( pos ) ),
                                           draw_explosion_radius, draw_explosion_color );
    }
    if( do_flashbang ) {
        explosion_handler::flashbang( *world, pos, flashbang_player_immune ? &player_character : nullptr );
    }
    if( fields_radius >= 0 && fields_type.id() ) {
        const effect_source field_source = source != nullptr
                                           ? effect_source( source ) : effect_source::empty();
        std::vector<tripoint_bub_ms> gas_sources = points_for_gas_cloud( here, pos, fields_radius );
        for( tripoint_bub_ms &gas_source : gas_sources ) {
            const int field_intensity = ccb::sim::random::range( world,
                                        fields_min_intensity, fields_max_intensity );
            here->add_field( gas_source, fields_type, field_intensity, 1_turns, true, field_source );
        }
    }
    if( scrambler_blast_radius >= 0 ) {
        for( const tripoint_bub_ms &dest : here->points_in_radius( pos, scrambler_blast_radius ) ) {
            // TODO: Use map aware 'scrambler_blast' when available.
            explosion_handler::scrambler_blast( *world, dest );
        }
    }
    if( emp_blast_radius >= 0 ) {
        // EMP light overlay. An EMP item with a real explosion block (e.g. the EMP
        // bomb) already draws emp_blast via that explosion's light_effect above; a
        // pure-EMP item like the EMP grenade has no explosion block (power < 0), so
        // draw the overlay here instead — otherwise its detonation is invisible.
        if( explosion.power < 0.0f && here != nullptr && options_manager::get_option<bool>(
                world->options(), "ANIMATIONS" ) &&
            bubble_map != nullptr && bubble_map->inbounds( here->get_abs( pos ) ) ) {
            vfx_emit e;
            e.shape = vfx_shape::disc;
            e.origin = bubble_map->get_bub( here->get_abs( pos ) );
            e.target = e.origin;
            e.radius = std::max( 1, emp_blast_radius );
            e.light = explosion_lights::emp_blast;
            explosion_handler::play_vfx( e, *here );
        }
        for( const tripoint_bub_ms &dest : here->points_in_radius( pos, emp_blast_radius ) ) {
            // TODO: Use map aware 'emp_blast' when available.
            explosion_handler::emp_blast( *world, dest );
        }
    }
    return 1;
}

void explosion_iuse::info( const item &, std::vector<iteminfo> &dump ) const
{
    if( explosion.power <= 0 ) {
        // TODO: List other effects, like EMP and clouds
        return;
    }

    dump.emplace_back( "TOOL", _( "Power at epicenter: " ), explosion.power );
    const shrapnel_data &sd = explosion.shrapnel;
    if( sd.casing_mass > 0 ) {
        dump.emplace_back( "TOOL", _( "Casing mass: " ), sd.casing_mass );
        dump.emplace_back( "TOOL", _( "Fragment mass: " ), string_format( "%.2f",
                           sd.fragment_mass ) );
    }
}

std::optional<int> explosion_iuse::explosion_safe_range() const
{
    return explosion.safe_range();
}

std::optional<int> explosion_iuse::max_explosion_blast_radius() const
{
    int radius = -1;
    if( fields_radius > radius ) {
        radius = fields_radius;
    }
    if( emp_blast_radius > radius ) {
        radius = emp_blast_radius;
    }
    if( explosion.power > -1 ) {
        const int tmp = static_cast<int>( std::sqrt( static_cast<double>( explosion.power / 4 ) ) );
        if( tmp > radius ) {
            radius = tmp;
        }
    }
    if( explosion.shrapnel.casing_mass > 0 ) {
        const int tmp = static_cast<int>( std::sqrt( explosion.power ) );
        if( tmp > radius ) {
            radius = tmp;
        }
    }
    if( do_flashbang && radius < 8 ) {
        radius = 8;
    }
    return radius;
}

