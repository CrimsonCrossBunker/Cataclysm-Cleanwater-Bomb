#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "character.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace

static const activity_id ACT_JACKHAMMER( "ACT_JACKHAMMER" );
static const activity_id ACT_PICKAXE( "ACT_PICKAXE" );
static const construction_str_id construction_constr_clear_rubble( "constr_clear_rubble" );
static const construction_str_id construction_constr_fill_pit( "constr_fill_pit" );
static const construction_str_id construction_constr_pit( "constr_pit" );
static const construction_str_id construction_constr_pit_shallow( "constr_pit_shallow" );
static const construction_str_id construction_constr_water_channel( "constr_water_channel" );
static const itype_id itype_hammer( "hammer" );
static const quality_id qual_PRY( "PRY" );


// TODO: Why does this exist?
std::optional<int> iuse::crowbar_weak( Character *p, item *it, const tripoint_bub_ms &pos )
{
    return iuse::crowbar( p, it, pos );
}

std::optional<int> iuse::crowbar( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( !p || !it ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    if( p->mind().activity.execution() == activity_execution::authoritative &&
        !valid_adjacent_tool_target( adjacent_tool_action::pry, *p, here, *it,
                                     here.get_abs( pos ) ) ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    const std::function<bool( const tripoint_bub_ms & )> f =
    [&here, p]( const tripoint_bub_ms & pnt ) {
        if( pnt == p->pos_bub( here ) ) {
            return false;
        } else if( here.has_furn( pnt ) ) {
            return here.furn( pnt )->prying->valid();
        } else if( const ter_id &t = here.ter( pnt ); !t->is_null() ) {
            return t->prying->valid();
        }
        return false;
    };

    std::optional<tripoint_bub_ms> pnt_;
    if( pos != p->pos_bub( here ) ) {
        pnt_ = pos;
    } else {
        std::vector<ccb::protocol::ChoiceOption> pry_hints;
        for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            if( f( cand ) ) {
                const tripoint_abs_ms abs_c = here.get_abs( cand );
                const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
                pry_hints.push_back( { cid, cid, true } );
            }
        }
        if( pry_hints.empty() ) {
            p->add_msg_if_player( m_info, _( "There is nothing to pry nearby." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const pry_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::target_coord(
                "iuse::pry", _( "Pry where?" ), std::move( pry_hints ) ) );
        if( pry_ans && !pry_ans->cancelled && pry_ans->target_coord ) {
            pnt_ = here.get_bub( tripoint_abs_ms(
                pry_ans->target_coord->x, pry_ans->target_coord->y, pry_ans->target_coord->z ) );
        }
    }
    if( !pnt_ ) {
        return std::nullopt;
    }

    const tripoint_bub_ms &pnt = *pnt_;

    const pry_data *prying;
    if( here.has_furn( pnt ) ) {
        prying = &here.furn( pnt )->prying->prying_data();
    } else {
        prying = &here.ter( pnt )->prying->prying_data();
    }

    if( !f( pnt ) ) {
        if( pnt == p->pos_bub() ) {
            if( it->typeId() == itype_hammer ) {
                p->add_msg_if_player( m_info, _( "You try to hit yourself with the hammer." ) );
                p->add_msg_if_player( m_info, _( "But you can't touch this." ) );
            } else {
                p->add_msg_if_player( m_info, _( "You attempt to pry open your wallet, "
                                                 "but alas.  You are just too miserly." ) );
            }
        } else {
            p->add_msg_if_player( m_info, _( "You can't pry that." ) );
        }
        return std::nullopt;
    }

    if( prying->prying_nails ) {
        p->assign_activity( prying_activity_actor( pnt, item_location{*p, it} ) );
        return std::nullopt;
    }

    // Doors need PRY 2 which is on a crowbar, crates need PRY 1 which is on a crowbar
    // & a claw hammer.
    // The iexamine function for crate supplies a hammer object.
    // So this stops the player (A)ctivating a Hammer with a Crowbar in their backpack
    // then managing to open a door.
    const int pry_level = ccb::domains::items::get_quality( *(it),  qual_PRY );

    if( pry_level < prying->prying_level ) {
        // This doesn't really make it clear to the player
        // why their attempt is failing.
        p->add_msg_if_player( _( "You can't get sufficient leverage to open that with your %1$s." ),
                              it->tname() );
        p->mod_moves( -50 ); // spend a few moves trying it.
        return std::nullopt;
    }

    p->assign_activity( prying_activity_actor( pnt, item_location{*p, it} ) );

    return std::nullopt;
}

std::optional<int> iuse::makemound( Character *who, item *tool, const tripoint_bub_ms &position )
{
    if( !who || !tool || ccb::domains::character::cant_do_mounted( *(who) ) ) {
        return std::nullopt;
    }
    map &here = target_map( who );
    const bool authority = who->mind().activity.execution() == activity_execution::authoritative;
    if( !authority &&
        !( who == &( who->world() != nullptr ? *who->world() : g->runtime() ).player() ) ) {
        return std::nullopt;
    }
    const auto target = authority ? std::make_optional( here.get_abs( position ) ) :
                        query_adjacent_tool_target( adjacent_tool_action::till, *who, here, *tool );
    return target && start_tilling_work( *who, locate_cutting_tool( *who, *tool ), *target ) ?
           std::optional<int>( 1 ) : std::nullopt;
}

static void start_construction_from_groups( const std::vector<construction_group_str_id> &groups )
{
    avatar &player_character = g->runtime().u();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();
    auto valid_pair = ccb::internal::crafting_split::valid_constructions_near_player(
                          groups, total_inv, player_character );
    map &here = target_map( &player_character );
    std::vector<ccb::protocol::ChoiceOption> hints;
    hints.reserve( valid_pair.first.size() );
    for( const auto &[pt, con_ptr] : valid_pair.first ) {
        ( void )con_ptr;
        const tripoint_abs_ms abs_p = here.get_abs( pt );
        const std::string cid = string_format( "%d,%d,%d", abs_p.x(), abs_p.y(), abs_p.z() );
        hints.push_back( { cid, cid, true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
            g != nullptr ? &g->runtime() : nullptr ),         ccb::protocol::ChoiceSpec::target_coord(
            "iuse::place_construction", _( "Construct where?" ), std::move( hints ) ) );
    if( !ans || ans->cancelled || !ans->target_coord ) {
        return;
    }
    const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
        ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
    ccb::internal::crafting_split::finish_place_construction( pnt, valid_pair.first, valid_pair.second );
}

std::optional<int> iuse::dig( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action dig that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    std::vector<construction> const &cnstr = get_constructions();
    auto const build = std::find_if( cnstr.begin(), cnstr.end(), []( const construction & it ) {
        return it.id == construction_constr_pit;
    } );
    auto const build_shallow = std::find_if( cnstr.begin(), cnstr.end(), []( const construction & it ) {
        return it.id == construction_constr_pit_shallow;
    } );

    start_construction_from_groups( { build->group, build_shallow->group } );

    return 0;
}

std::optional<int> iuse::dig_channel( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action dig_channel that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    std::vector<construction> const &cnstr = get_constructions();
    auto const build = std::find_if( cnstr.begin(), cnstr.end(), []( const construction & it ) {
        return it.id == construction_constr_water_channel;
    } );

    start_construction_from_groups( { build->group } );
    return 0;
}

std::optional<int> iuse::fill_pit( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action fill_pit that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    std::vector<construction> const &cnstr = get_constructions();
    auto const build = std::find_if( cnstr.begin(), cnstr.end(), []( const construction & it ) {
        return it.id == construction_constr_fill_pit;
    } );

    start_construction_from_groups( { build->group } );
    return 0;
}

std::optional<int> iuse::clear_rubble( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action clear_rubble that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    std::vector<construction> const &cnstr = get_constructions();
    auto const build = std::find_if( cnstr.begin(), cnstr.end(), []( const construction & it ) {
        return it.id == construction_constr_clear_rubble;
    } );

    start_construction_from_groups( { build->group } );
    return 0;
}

std::optional<int> iuse::siphon( Character *p, item *, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    const std::function<bool( const tripoint_bub_ms & )> f = [&here]( const tripoint_bub_ms & pnt ) {
        const optional_vpart_position vp = here.veh_at( pnt );
        return !!vp;
    };

    vehicle *v = nullptr;
    bool found_more_than_one = false;
    for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        const optional_vpart_position vp = here.veh_at( pos );
        if( !vp ) {
            continue;
        }
        vehicle *vfound = &vp->vehicle();
        if( v == nullptr ) {
            v = vfound;
        } else {
            //found more than one vehicle?
            if( v != vfound ) {
                v = nullptr;
                found_more_than_one = true;
                break;
            }
        }
    }
    if( found_more_than_one ) {
        std::vector<ccb::protocol::ChoiceOption> veh_hints;
        for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            if( f( cand ) ) {
                const tripoint_abs_ms abs_c = here.get_abs( cand );
                const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
                veh_hints.push_back( { cid, cid, true } );
            }
        }
        if( veh_hints.empty() ) {
            p->add_msg_if_player( m_info, _( "There is nothing to siphon from nearby." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const siph_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::target_coord(
                "iuse::siphon_veh", _( "Siphon from where?" ), std::move( veh_hints ) ) );
        if( !siph_ans || siph_ans->cancelled || !siph_ans->target_coord ) {
            return std::nullopt;
        }
        const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
            siph_ans->target_coord->x, siph_ans->target_coord->y, siph_ans->target_coord->z ) );
        const optional_vpart_position vp = here.veh_at( pnt );
        if( vp ) {
            v = &vp->vehicle();
        }
    }

    if( v == nullptr ) {
        p->add_msg_if_player( m_info, _( "There's no vehicle there." ) );
        return std::nullopt;
    }
    std::vector<vpart_reference> tanks;
    std::vector<ccb::protocol::ChoiceOption> tank_opts;
    for( const vpart_reference &vp : v->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vp.part().contains_liquid() ) {
            tank_opts.push_back( {
                std::to_string( tanks.size() ),
                string_format( "%s (%s)", vp.part().name(),
                               vp.part().get_base().only_item().tname() ),
                true
            } );
            tanks.push_back( vp );
        }
    }
    if( tanks.empty() ) {
        p->add_msg_if_player( m_info, _( "The vehicle has no liquid fuel left to siphon." ) );
        return std::nullopt;
    }
    int tank_idx = 0;
    if( tanks.size() > 1 ) {
        const ccb::protocol::ChoiceAnswer *const tank_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::siphon_tank", _( "Select tank to siphon:" ), std::move( tank_opts ) ) );
        if( !tank_ans || tank_ans->cancelled || !tank_ans->selected_index ||
            *tank_ans->selected_index < 0 ||
            static_cast<std::size_t>( *tank_ans->selected_index ) >= tanks.size() ) {
            return std::nullopt;
        }
        tank_idx = *tank_ans->selected_index;
    }
    const vpart_reference &tank = tanks[tank_idx];
    if( cata_mp::client_siphon_vehicle( *p, here, *v, tank.part() ) ) {
        return 1;
    }
    item liquid( tank.part().get_base().only_item() );
    const int liq_charges = liquid.charges;
    liquid_dest_opt liquid_target;
    if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, v,
                                       tank.part_index() ) ) {
        ccb::domains::vehicles::fuel::drain( *v, here, tank.part_index(), liq_charges - liquid.charges );
        ccb::domains::vehicles::kinematics::invalidate_mass( *v );
    }
    return 1;
}

static std::optional<int> dig_tool( Character *p, item *it, const tripoint_bub_ms &target,
                                    activity_id activity, const std::string &prompt,
                                    const std::string &fail, const std::string &success )
{
    if( !p || !it ) {
        debugmsg( "Misconfigured call to dig_tool, invalid character or item pointer" );
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }

    map &here = target_map( p );
    if( p->mind().activity.execution() == activity_execution::authoritative &&
        !valid_adjacent_tool_target( activity == ACT_PICKAXE ? adjacent_tool_action::mine :
                                     adjacent_tool_action::drill, *p, here, *it,
                                     here.get_abs( target ) ) ) {
        return std::nullopt;
    }
    tripoint_bub_ms pnt( target );
    // This should only be true when called through activating the item directly. That is, the player activated it.
    if( target == p->pos_bub() ) {
        const ccb::protocol::ChoiceAnswer *const dig_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::target_coord( "iuse::dig_tool", prompt ) );
        if( !dig_ans || dig_ans->cancelled || !dig_ans->target_coord ) {
            return std::nullopt;
        }
        pnt = here.get_bub( tripoint_abs_ms(
            dig_ans->target_coord->x, dig_ans->target_coord->y, dig_ans->target_coord->z ) );
    }

    if( ccb::domains::maps::impassable_field_at( here,  pnt ) ) {
        std::optional<field_entry> null_zone = ccb::domains::maps::get_impassable_field_at( here,  pnt );
        p->add_msg_if_player( m_warning, _( "You can't make it through the %s there." ),
                              null_zone->name() );
        return std::nullopt;
    }
    const bool mineable_furn = here.has_flag_furn( ter_furn_flag::TFLAG_MINEABLE, pnt );
    const bool mineable_ter = here.has_flag_ter( ter_furn_flag::TFLAG_MINEABLE, pnt );
    if( !mineable_furn && !mineable_ter ) {
        p->add_msg_if_player( m_info, fail );
        return std::nullopt;
    }
    if( here.veh_at( pnt ) ) {
        p->add_msg_if_player( _( "There's a vehicle in the way!" ) );
        return std::nullopt;
    }

    const bool using_jackhammer = it->type->can_use( "JACKHAMMER" );
    if( using_jackhammer && here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_WALL, pnt ) &&
        !it->has_flag( flag_MULTI_DRILL ) ) {
        p->add_msg_if_player( _( "You can't mine a wall with a %s!" ), it->tname() );
        return std::nullopt;
    }

    // FIXME: Activity is interruptable but progress is not saved!
    time_duration digging_time = 30_minutes;
    if( activity == ACT_PICKAXE ) {
        /** @EFFECT_STR decreases time to dig with a pickaxe */
        digging_time += ( ( CHARACTER_STAT_MAX + 4 ) -
                          std::min( ccb::domains::character::get_arm_str( *(p) ), CHARACTER_STAT_MAX ) ) * 5_minutes;
    }

    if( here.has_flag( ter_furn_flag::TFLAG_FLAT, pnt ) ) {
        // We're breaking up some flat surface like pavement, which is much easier
        digging_time /= 2;
    }

    const item_location mining_tool( *p, it );
    const tripoint_abs_ms pnt_abs = here.get_abs( pnt );
    if( activity == ACT_JACKHAMMER ) {
        p->assign_activity( jackhammer_activity_actor( mining_tool, pnt_abs, digging_time ) );
    } else if( activity == ACT_PICKAXE ) {
        p->assign_activity( pickaxe_activity_actor( mining_tool, pnt_abs, digging_time ) );
    }

    // You can mine either furniture or terrain, and furniture goes first,
    // according to @ref map::bash_ter_furn()
    std::string mining_what = mineable_furn ? here.furnname( pnt ) : here.tername( pnt );
    p->add_msg_if_player( success, mining_what, it->tname() );

    return 0; // handled when the activity finishes
}

std::optional<int> iuse::jackhammer( Character *p, item *it, const tripoint_bub_ms &pos )
{
    return dig_tool( p, it, pos, ACT_JACKHAMMER,
                     _( "Drill where?" ), _( "You can't drill there." ),
                     _( "You start drilling into the %1$s with your %2$s." ) );

}

std::optional<int> iuse::pick_lock( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( !p || !it || ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    std::optional<tripoint_bub_ms> target = pos;
    if( pos == p->pos_bub() ) {
        if( !( p == &( p->world() != nullptr ? *p->world() : g->runtime() ).player() ) ||
            p->mind().activity.execution() == activity_execution::authoritative ) {
            return std::nullopt;
        }
        target = lockpick_activity_actor::select_location( static_cast<avatar &>( *p ) );
    }
    if( !target || !valid_adjacent_tool_target( adjacent_tool_action::lockpick, *p, here,
            *it, here.get_abs( *target ) ) ) {
        return std::nullopt;
    }
    p->assign_activity( lockpick_activity_actor::use_item( item_location( *p, it ),
            here.get_abs( *target ), *p ) );
    return 1;
}

std::optional<int> iuse::pickaxe( Character *p, item *it, const tripoint_bub_ms &pos )
{
    return dig_tool( p, it, pos, ACT_PICKAXE,
                     _( "Mine where?" ), _( "You can't mine there." ), _( "You strike the %1$s with your %2$s." ) );

}

