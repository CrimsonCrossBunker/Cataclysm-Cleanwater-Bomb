#include "iuse_actor.h"
#include "sim/world/choice_session.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"

#include <color.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/items/item_firearm_ops.h"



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
std::optional<RGBColor> paint_vehicle_select_color()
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
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
            g != nullptr ? &g->runtime() : nullptr ),         ccb::protocol::ChoiceSpec::select_one(
            "iuse_actor::paint_vehicle_color", _( "Choose paint color" ), std::move( options ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= colors.size() ) {
        return std::nullopt;
    }
    return colors[*ans->selected_index].first;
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
    const std::optional<RGBColor> chosen = paint_vehicle_select_color();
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
    const ccb::protocol::ChoiceAnswer *const first_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
    const ccb::protocol::ChoiceAnswer *const second_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
    int painted = 0;
    for( const tripoint_bub_ms &pt : here->points_in_rectangle( first.position.value(),
            second.position.value() ) ) {
        if( charges_used + charge_cost > static_cast<float>( ammo ) ) {
            break;
        }
        const optional_vpart_position ovp = here->veh_at( pt );
        if( !ovp.has_value() ) {
            continue;
        }
        if( target != nullptr && &ovp->vehicle() != target ) {
            continue;
        }
        const std::optional<vpart_reference> vpr = ovp->part_displayed();
        if( !vpr.has_value() ) {
            continue;
        }
        vehicle_part &vp = vpr->part();
        // NO_PAINT parts keep their own art (set_color would no-op); skip so we
        // neither count them nor spend paint on them.
        if( vp.info().has_flag( "NO_PAINT" ) ) {
            continue;
        }
        if( vp.has_custom_color() && vp.get_color().fg == color ) {
            continue;
        }
        vp.set_color( color, color );
        charges_used += charge_cost;
        painted += 1;
    }

    if( painted == 0 ) {
        p->add_msg_if_player( m_info, _( "There is nothing there you can paint." ) );
        return 0;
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
        music::deactivate_music_id( music::music_id::mp3 );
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
    return g ? g->runtime().primary_map() : nullptr;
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
        sounds::sound( bubble_map->get_bub( here->get_abs( pos ) ), sound_volume, sound_type,
                       sound_message.translated(), true,
                       sound_id, sound_variant );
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
    Character &player_character = ( p != nullptr && p->world() != nullptr ) ? p->world()->player() :
                                  ( ( here != nullptr &&
                                      here->world() != nullptr ) ? here->world()->player() : g->runtime().player() );
    Character *source = p;
    if( it.has_var( "last_act_by_char_id" ) ) {
        character_id thrower( it.get_var( "last_act_by_char_id", 0 ) );
        if( thrower == player_character.getID() ) {
            source = &player_character;
        } else {
            source = g->find_npc( thrower );
        }
    }

    if( explosion.power >= 0.0f ) {
        explosion_handler::explosion( source, here, pos, explosion );
    }

    apply_ammo_effects( source, pos, ammo_effects, 0 );

    const map *bubble_map = resolve_bubble_map( here, source );

    // todo: potentially move all this custom explosion stuff to json ammo_effects?
    if( draw_explosion_radius >= 0 && bubble_map != nullptr &&
        bubble_map->inbounds( here->get_abs( pos ) ) ) {
        explosion_handler::draw_explosion( bubble_map->get_bub( here->get_abs( pos ) ),
                                           draw_explosion_radius, draw_explosion_color );
    }
    if( do_flashbang ) {
        // TODO: Use map aware 'flashbang' operation when available.
        explosion_handler::flashbang( pos, flashbang_player_immune ? &player_character : nullptr );
    }
    if( fields_radius >= 0 && fields_type.id() ) {
        const effect_source field_source = source != nullptr
                                           ? effect_source( source ) : effect_source::empty();
        std::vector<tripoint_bub_ms> gas_sources = points_for_gas_cloud( here, pos, fields_radius );
        for( tripoint_bub_ms &gas_source : gas_sources ) {
            const int field_intensity = ccb::sim::random::range( player_character.world(),
                                        fields_min_intensity, fields_max_intensity );
            here->add_field( gas_source, fields_type, field_intensity, 1_turns, true, field_source );
        }
    }
    if( scrambler_blast_radius >= 0 ) {
        for( const tripoint_bub_ms &dest : here->points_in_radius( pos, scrambler_blast_radius ) ) {
            // TODO: Use map aware 'scrambler_blast' when available.
            explosion_handler::scrambler_blast( here->world() != nullptr ? *here->world() : g->runtime(),
                                                dest );
        }
    }
    if( emp_blast_radius >= 0 ) {
        // EMP light overlay. An EMP item with a real explosion block (e.g. the EMP
        // bomb) already draws emp_blast via that explosion's light_effect above; a
        // pure-EMP item like the EMP grenade has no explosion block (power < 0), so
        // draw the overlay here instead — otherwise its detonation is invisible.
        if( explosion.power < 0.0f && options_manager::get_option<bool>( ( p != nullptr &&
                p->world() != nullptr ? p->world()->options() : ( g != nullptr ? g->runtime().options() :
                        nullptr ) ),  "ANIMATIONS" ) &&
            bubble_map != nullptr && bubble_map->inbounds( here->get_abs( pos ) ) ) {
            vfx_emit e;
            e.shape = vfx_shape::disc;
            e.origin = bubble_map->get_bub( here->get_abs( pos ) );
            e.target = e.origin;
            e.radius = std::max( 1, emp_blast_radius );
            e.light = explosion_lights::emp_blast;
            explosion_handler::play_vfx( e );
        }
        for( const tripoint_bub_ms &dest : here->points_in_radius( pos, emp_blast_radius ) ) {
            // TODO: Use map aware 'emp_blast' when available.
            explosion_handler::emp_blast( here->world() != nullptr ? *here->world() : g->runtime(), dest );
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

